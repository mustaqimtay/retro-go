# GBA feasibility on the two ESP32-S3 handhelds

**Phase 1 and 2 review · 29 December 2026 · feature/gba-xtensa**

**Recommendation — prototype Jonny Cau’s gpSP and xjit in a separate `gbsp` app with a small frontend written against this fork.** Keep ESP-IDF 4.4.8 for all five existing apps. Use a separate 5.5.5 build for GBA. Start with the ST7789 wiring that has a working microSD slot. The JIT runs in ESP32-S3 QEMU. Sustained Pokémon performance, audio stability and compatibility with the physical consoles are open questions.

**Storage determines whether this can ship.** Neither internal FAT volume can hold a raw 16 or 32 MiB cartridge. Paging solves the RAM limit only. A display port is feasible for each wiring, but a flash-only device cannot meet the raw cartridge requirement as configured. Initial emulator tests can proceed without hardware changes. No console, SD card, original save or existing source file was written during this review.

## Local baseline

The checkout was clean on `master` at `6bb50038`, the merge of `devkit-targets-link-power` at `514f0657`. Both trees are identical. The new branch starts at the merge. I verified public ducalex/master at `4ced1206`, matching the local upstream reference. The [complete file inventory](gba-upstream-delta.tsv) lists added lines, deleted lines and path for every difference. There are 16 commits including merges, 72 changed paths, 4,168 additions and 37 deletions.

The custom changes to preserve are grouped below.

- **Targets and hardware.** Target selection, original DevKit pin and rotation changes, disabled battery sensing and SD on ILI9341, link and both ST7789 wirings, flash and USB test variants, optional one-shot GBC autostart, VFS inspection utility and GPIO reset before LCD DC/RST setup.
- **GB/GBC saves.** Loaded bank bits accumulate. Quick saves update existing SRAM in place and fall back to a full write. Nonpositive or unset autosave delays default to five seconds. Keep the paths, RTC and state behavior intact.
- **Link.** The target regex in `retro-core/CMakeLists.txt` enables `GB_LINK` in both gnuboy and main. Serial port hooks in `cpu.c` use `gblink.c` for pairing, numbered exchanges, duplicate suppression, retries, timeout and clock synchronization. The app supplies menu, backup, restore, connection recovery and frame/idle callbacks. State loading is blocked during a link.
- **Radio and power.** `link_radio.c` uses ESP-NOW broadcast, station mode, channel 1, reduced Wi-Fi buffers, RAM settings, NVS calibration, the event loop and FreeRTOS notifications. It requests 5 dBm, disables Wi-Fi sleep for latency and deinitializes the radio on exit. Bank zero stays local where possible, later ROM banks prefer PSRAM. The temporary 25% backlight and 20% volume caps preserve user settings. The shared GUI, audio and display hooks, desktop message queue success flags, test harnesses, documentation and ignore rules are also local changes.

### Hardware identification

The existing build caches select `esp32-s3-devkit-link`. The two archived low-power binaries identify that target and `esp32-s3-devkit-st7789-v2-flash` as the most likely recent pair. The backup tables show earlier layouts too. These are build and backup observations. Live wiring, storage media and installed versions were not queried.

| Target | Screen and wiring | ROM storage | GB link |
|---|---|---|---|
| `esp32-s3-devkit` | ILI9341 | internal at 0x470000 | off |
| `esp32-s3-devkit-link` | ILI9341 | internal at 0x5f0000 | on |
| `esp32-s3-devkit-st7789` | ST7789 first | microSD | on |
| `esp32-s3-devkit-st7789-flash` | ST7789 first | internal at 0x5f0000 | on |
| `esp32-s3-devkit-st7789-v2` | ST7789 second | microSD | on |
| `esp32-s3-devkit-st7789-v2-flash` | ST7789 second | internal at 0x5f0000 | on |

The `-remote` variant is a bare-board USB test tool. Keep it off handhelds. All six console builds use 320×240 landscape SPI2 at 40 MHz and external I²S. In MOSI/CLK/CS/DC/backlight/reset order, first wiring uses 12/48/14/47/39/3 and v2 uses 42/2/39/41/1/40. I²S BCK/WS/data changes from 41/42/40 to 10/11/9. SD SPI3 MISO/MOSI/CLK/CS changes from 9/11/13/10 to 47/48/21/38. The reference ILI9341 target has different pins. Never substitute its binary.

### Reproducible builds and link tests

I exported a fresh Git archive per target, set `PROJECT_VER=1.46-24-g6bb50`, loaded the environment from [FLASH.md](../FLASH.md), and ran `python rg_tool.py --target <target> build` for each one. This avoids sharing generated sdkconfig, app builds or partition files. The baseline used ESP-IDF 4.4.8, Python 3.11.16, Xtensa GCC 8.4.0 and CMake 3.23.1. Generated settings on the link build select 240 MHz, 16 MiB flash, 80 MHz octal PSRAM, 16/32 KiB instruction/data caches, a 32 KiB internal allocation threshold and a 32 KiB internal reserve. PSRAM size is auto-detected and absence can be ignored. GBA should check actual capacity at startup.

All 30 clean application builds succeeded. The ILI link build warned about unused input and updater code and missing initializers for the two optional link handlers in Lynx. Sizes are bytes. The smallest margin is 848 bytes for Doom on the first SD wiring. Even small changes to shared drivers can exceed that slot.

| Target | launcher | retro-core | prboom-go | gwenesis | fmsx |
|---|---:|---:|---:|---:|---:|
| `esp32-s3-devkit` | 921,920 | 934,432 | 775,152 | 979,008 | 580,688 |
| `esp32-s3-devkit-link` | 921,920 | 1,293,952 | 775,152 | 979,024 | 580,688 |
| `esp32-s3-devkit-st7789` | 933,920 | 1,304,624 | 785,584 | 989,552 | 591,232 |
| `esp32-s3-devkit-st7789-flash` | 922,288 | 1,293,248 | 774,464 | 978,288 | 580,064 |
| `esp32-s3-devkit-st7789-v2` | 933,568 | 1,304,272 | 785,264 | 989,184 | 590,848 |
| `esp32-s3-devkit-st7789-v2-flash` | 921,952 | 1,292,880 | 774,128 | 977,936 | 579,696 |

The [build manifest](gba-baseline.csv) gives exact binary and slot sizes, spare bytes, static memory from IDF 4.4.8 map analysis and SHA-256 for each build. The slot comparison uses the archived original ILI table for the base target and the link table for the other five. IRAM includes vectors and text. D/IRAM includes initialized data and BSS. These share physical SRAM and cannot be subtracted from independent pools to infer runtime heap. The link ILI9341 core used 125,422 and 57,813 bytes respectively. Its 278,912 bytes of slot slack are inside the running app partition.

| Test | Observed result |
|---|---|
| Existing simulator, SDL2 desktop and S3 partner | Built. Partner app 586,336 bytes. |
| `desktop/scripts/menus.txt` with two local instances | Initial sandbox run failed pairing. The localhost UDP rerun completed with both scripts returning 0, all explicit link/frame checks passing and no sanitizer errors. Covered connection, menu hold, loss, pause, reconnect, disconnect and restore flow. No claim of physical RF or independent visual validation. |
| `sim/test.sh` with copies of existing Crystal data | 26/26 reported FAIL. Both available saves have six party members and start on different maps. The scripts require specific two-member parties near Elm’s lab. Even clean trade reached zero serial exchanges. Trade and battle remain unverified until matching RED and BLUE fixtures are available. |
| Additional isolated protocol test | Two instances of unchanged `gblink.c` exchanged 1,024 ordered bytes with 524 dropped packets, 300 duplicates and 524 retries. Exactly 1,024 served. Both timed out during a simulated outage, paired again and exchanged the next byte. |

[LINK_CABLE.md](../LINK_CABLE.md) records an earlier real Crystal trade and battle and about 31 KiB internal memory free. That evidence predates the low-power changes. The host tests cannot validate supply peaks, radio range, battery stability, actual controls or all emulator gameplay.

## Flash and storage decision

The [link table](../retro-core/link-cable-partitions.csv), cached binary and later ILI backup agree. Launcher begins at 0x10000, Doom at 0x210000, gwenesis at 0x2d0000, fMSX at 0x3d0000, core at 0x470000 and FAT at 0x5f0000. The 0xa10000-byte FAT allocation is 10.0625 MiB before overhead. The older ILI backup has a 1 MiB core at 0x110000 and 11.5625 MiB FAT starting at 0x470000. Writing the link layout there risks immediate data loss.

- **No current table contains `gbsp`.** The link table leaves 0x110000–0x20ffff unlisted for rollback. Ashkan’s measured 968,832-byte app would fit by 79,744 bytes, with no guarantee for a different port. Using this gap would sacrifice the old core copy and require a table change. It is occupied in the original layout.
- **SD-only prototype.** After explicit approval, consider a dedicated layout preserving all five offsets with an additional OTA slot for GBA. Prefer a spare board. A 2 MiB reservation like Ashkan’s requires a separately verified free region. Never treat an ignored FAT partition as empty. Preserve rollback and all data until a board-specific migration is agreed.
- **Flash-only consoles.** No repartitioning can fit firmware plus a full 16 MiB raw file in 16 MiB total. Use small synthetic tests or a verified working external storage path. The old ILI SD path is disabled. The v2 SD build is viable only if that reader and card work. Compressed or trimmed images would require separate validation and do not satisfy the raw-file goal.
- **Tooling hazard.** Root `partitions.csv` is a dummy. `rg_tool.py` and `tools/mkfw.py` pack apps sequentially and can grow aligned slots. They do not reproduce the custom link table. Also, the internal FAT mount in `rg_storage.c` enables formatting on mount failure. An experimental build should fail closed. No image installation, table write or hardware access was performed.

## Independent reference audit

I cloned all three requested repositories outside this checkout. The two Cau links are mirrors under ashkan89. Their visible heads contain Cau’s commits through 11 October 2026. The [Turbo project](https://github.com/ashkan89/esp32-emu-turbo/tree/ac1baa42b01a0849e83c6dc1b6efca4c0bd66303) pins pjcau/retro-go at `c4155ff7`. Git requested credentials for that frontend and for the current pjcau originals. I could inspect the mirrored core and test programs, but could not verify the complete Cau frontend or whether newer public work supersedes those snapshots.

| Area | [Cau engine 7c38b85](https://github.com/ashkan89/xtensa-68000-dynarec/tree/7c38b859c3d8ea35462175752137fd075292bc1a) | [Shirian Retro-Go bdbc88aa](https://github.com/ashkan89/retro-go/tree/bdbc88aa3852262bf0a54ab5f77a61b1dab00db3/gbsp) |
|---|---|---|
| History | September 30 brought register caching, VRAM snapshots and self-modifying-code fallback. October 10–11 changed idle-loop and timer behavior. | Added S3 JIT in `e690130b` on December 5. `e7bffec9` and `f7fc6639` optimized it. App changes continued through December 28, including P4 work. |
| Native coverage | gpSP `cpu_threaded.c` plus Xtensa emitters, memory helpers, ROM and RAM blocks, direct chaining, flag liveness, compact encodings and r0–r2 held in host registers. Broad ARM/Thumb path with helper calls. | S3 CMake excludes RV32 and `cpu_threaded.c`. Its separate emitter targets hot cartridge arithmetic, shifts, branches, same-page literals and selected aligned work RAM loads. BIOS, RAM execution and unsupported operations fall back to the interpreter. |
| Executable memory | `xjit_exec.c` allocates 64 KiB-aligned PSRAM, maps an executable alias via `esp_mmu_map`. Test reserves 2 MiB ROM code plus 384 KiB RAM code. | `xtensa_jit.c` checks the existing instruction alias at both ends via `esp_mmu_paddr_to_vaddr`. Two rotating 128 KiB banks and 1,024 × 16-byte internal entries. |
| Coherency and safety | Whole-line data writeback and instruction invalidation, then memw/isync. Hot stub ignores sync errors. Core flags translation storms. Documented game-specific crash recovery belongs to the missing frontend. | Checks both sync results and disables JIT on failure. Also falls back if PSRAM allocation or alias validation fails. No equivalent per-game crash policy verified. |
| ROM and state | Up to four 1 MiB blocks in JIT bench, 32 KiB pages, sticky pages and eviction. Seek/read results need checking. 416 KiB state. Can borrow a cache block between frames. | S3 caps ROM at 4 MiB and budgets 3 MiB for runtime. 32 KiB file-backed reads. Uses libretro serialization and Retro-Go state, resume and screenshot handlers. |
| CPU and video | Core 0 runs CPU, timers, DMA and audio. Core 1 consumes line snapshots, with optional 96 KiB VRAM copy. Three buffers documented for the board app. The standalone bench uses one. | Software raster on S3, separate display worker, optional second framebuffer and borrowed submission. Hardware PPA and RV32 results apply to P4. |
| Sound and saves | 32,768 Hz, m4a mixer acceleration, dirty flag and 128 KiB backup. Documented frontend saves after one second, at menu and shutdown. | Libretro PCM callbacks, pacing accounts for audio wait. CRC-based battery writes every ten seconds, on menu and shutdown. |
| Dependencies | gpSP, xjit, IDF heap/MMU/cache, FreeRTOS, VFS, timers and the open replacement BIOS. No need to import the M68K backend. | Complete app tied to its fork’s display borrowing, player input, audio timing and frameskip APIs. S3 build also resolves TinyUSB and USB HID. |
| Distribution | Repository declares GPLv2. gpSP includes GPL-2.0-or-later headers and the Normmatt/VBA replacement BIOS includes source and GPLv2 attribution. | Fork declares its app GPL-3.0-or-later. S3 emitter files include GPL-2.0-or-later headers. |

Preserve notices and corresponding source, including the replacement BIOS and build scripts. Check each file’s grant before redistribution. The local [license notes](../README.md#license) specify GPLv2 with component exceptions. Avoid combining a GPLv3 frontend with GPLv2-only code without resolving compatibility. A fresh adapter avoids importing that frontend and its fork-wide APIs.

**Choice A with a local adapter.** Cau has the strongest physical gameplay evidence. Shirian is a reasonable comparison build if memory or coverage proves problematic. A direct hybrid would couple libretro callbacks and different memory, screen and save ownership to a core whose tested entry points are `execute_arm_translate`, `gbsp_render_start` and `sound_read_samples`. Neither source inspection nor the tests establish cross-fork state compatibility.

### Build and execution evidence

The separate IDF 5.5.5 installation used commit `b774170f`, GCC 14.2.0 and Espressif QEMU 9.2.2 (20260417), with its own tools and Python environment. Docker was unavailable. Native macOS tools ran the tests with 8 MiB emulated octal PSRAM. The first sandboxed network and process checks failed. Reruns with the required access resolved those environmental errors.

| Isolated test | Result |
|---|---|
| Cau `test/gbajit-test` with `GBAJIT=1` | 4.4.8 fails on missing `esp_mm`. 5.5.5 built **502,128 bytes**. This is a benchmark without Retro-Go UI, hardware display or audio drivers. ELF contains `execute_arm_translate`. The linker discarded the unused interpreter entry, so this size excludes a working dual-engine frontend. |
| Shirian `esp32-s3-n16r8-ili9341 build gbsp` | 4.4.8 fails dependency resolution because TinyUSB requires IDF ≥5.0. 5.5.5 built **968,832 bytes**. Verified Xtensa compiler and dispatch symbols. This is an app for different wiring. |
| Shirian `core/tests/xtensa-jit` | Built **281,136 bytes**. QEMU reported differential tests passed, including conditional ARM/Thumb, shift, load, loop and bank reuse checks. Synthetic loop gave r6=1700 and zero remaining cycles on both paths. |
| Existing ILI link core on 5.5.5 | Separate unchanged copy failed in `retro-core/main/link_radio.c:100`. The declaration of `esp_random()` now requires `esp_random.h`. No edits made. Other migration issues may remain. |
| Mixed SDK boot experiment | The ILI link launcher’s 4.4.8 bootloader (21,408 bytes) booted Cau’s 5.5.5 test using its factory test table in QEMU. All 600 frames completed. OTA app selection, physical flash, NVS, FAT and return to launcher still need testing. |

The Cau test ELF used 96,671 bytes of IRAM vectors plus text, 170,836 bytes of internal data plus BSS and 364,544 bytes of external BSS. The Shirian app used 82,471, 65,648 and 1,268,032 respectively. Different workloads prevent a direct capacity comparison. Cau’s test selected 32/64 KiB caches and disabled system memory protection. Shirian’s app used 16/32 KiB caches with system memory protection on. Evaluate the minimum required permissions locally in GBA. Avoid global SDK or protection changes. See [Espressif’s cache synchronization guidance](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/system/mm_sync.html).

### What ran without a console

I built Cau’s native `test/gbahost` interpreter and renderer benchmark binaries. Original synthetic ARM/Thumb programs read the final word of 8, 16 and 32 MiB raw cartridges, wrote distinct bytes to address zero in both 64 KiB flash banks, copied the results to work RAM and painted a pixel. With an 8 MiB host cache, the larger probes returned `1fed0010` and `1fed0020` with bank values `a7` and `35`. The observed work RAM values survived state reload. This tests banking and state handling in memory. Durable writes and power-loss recovery remain untested.

The QEMU test partition limits ROMs to 8 MiB. Using the 8 MiB probe, a frame-three host state and the same input sequence, native interpretation and LX7 recompilation matched at both checkpoints. The Thumb loop repeatedly read outside the 4 MiB JIT build’s ROM cache.

| Frames | RGB565 hash | Audio hash |
|---|---|---|
| 300 | `f09d95c0` | `d3209dc5` |
| 600 | `29498b80` | `25249dc5` |

The synthetic audio was silent. QEMU emitted timing calibration warnings. The measured free memory just after state load was **105 KiB internal and 468 KiB PSRAM**, before the optional VRAM copy. A further two 240×160 RGB565 frames cost 150 KiB. Adding a 96 KiB copy leaves roughly 222 KiB before frontend, filesystem and audio overhead. Begin with a 3 MiB ROM cache and reserve state scratch space first. Profile 4 MiB only if the largest contiguous allocation and minimum heap support it. None of the QEMU timings estimates physical FPS.

## Performance on these panels

[Cau’s GBA results](https://github.com/ashkan89/xtensa-68000-dynarec/blob/7c38b859c3d8ea35462175737fd075292bc1a/docs/gba.md) report approximately 60 emulated and shown FPS for Italian FireRed in a group of games. The same report lists Mario Kart races at 44–51. [The measurement setup](https://github.com/ashkan89/xtensa-68000-dynarec/blob/7c38b859c3d8ea35462175752137fd075292bc1a/docs/performance.md) used an ILI9488 on an 8-bit 20 MHz parallel bus. [Cau’s optimization notes](https://pjcau.github.io/esp32-emu-turbo/docs/software/optimizations) describe the impact of renderer scheduling and instruction cache contention. [Shirian’s S3 optimization commit](https://github.com/ashkan89/retro-go/commit/f7fc6639) explicitly leaves physical gameplay unmeasured. No equivalent Emerald result was verified.

At 240 MHz, each core gets about 4.02 million cycles per GBA frame. One 40 MHz SPI lane carries at most 5 MB/s before commands, gaps, conversion, DMA refill and contention. The figures below assume every pixel in the window changes.

| RGB565 window | Bytes | Minimum wire time | Ideal complete transfers/s |
|---|---:|---:|---:|
| 240×160 native | 76,800 | 15.36 ms | 65.1 |
| 320×213 aspect fit | 136,320 | 27.26 ms | 36.7 |
| 320×240 stretch | 153,600 | 30.72 ms | 32.6 |

At 59.73 Hz the native window leaves about 1.38 ms of wire-time margin. Thirty displayed FPS is a reasonable initial target. Sustained 50–60 requires native output or substantial unchanged regions, efficient overlap and a fast scene. Fixed alternate-frame display gives only 29.86 FPS. Account separately for slow emulation and missed presentations. One 32 KiB page takes at least 13.1 ms at a nominal 20 MHz single-lane SD clock. Actual latency includes card and filesystem delays. Record tail latency and audio underruns during area transitions and saves.

## Implementation sequence after review

1. **Keep a standalone test lane.** Pin the engine and license files under a future `gbsp/components/` with gpSP and xjit, plus `gbsp/CMakeLists.txt`, `gbsp/main/CMakeLists.txt` and app-only `sdkconfig.defaults.esp32s3`. Build from a separate IDF 5.5.5 shell and build directory. Keep all five shipping apps on 4.4.8. Use the reference QEMU bench, new synthetic probes and interpreter comparison before any hardware step. Do not enable GBA multiplayer.
2. **Write the smallest local frontend.** In `gbsp/main/main.c` connect existing `rg_system`, input, display, audio and storage interfaces. Keep current target headers, GPIO, SD, I²S and LCD initialization. Use the bundled open BIOS, raw `/roms/gba/*.gba` and the existing `/sd` mount. Keep Select+Start and Select+A ahead of configurable GBA-only L/R chords. Test that virtual buttons suppress stray game input. Keep the serial mode disabled with a separate interface for future work.
3. **Make failure safe.** Link both execution paths explicitly. Reject unusable PSRAM, fall back to the interpreter on executable mapping or publication failure and switch at a frame boundary on repeated invalidations. Provide a per-ROM disable flag, crash recovery and manual override. Test the full return path, including cache invalidation on state load. Keep hot helpers in IRAM only where measured. Check page seeks and complete reads before publishing mappings. Limit the cache using the largest free blocks and validate eviction, truncated files and removal of storage.
4. **Preserve saves.** Add GBA-only handlers under `gbsp/main/`. Use distinct `retro-go/saves/gba/` paths, complete writes with verified lengths, backup and recoverable replacement, retries on error, and flush before menus and shutdown. Check 128 KiB bank switching and reboot persistence for BPRE/BPRI. BPEE also needs RTC auto-detection and correct elapsed time. The reference bench forces RTC off. Test SRAM and EEPROM, slots, resume, screenshots, JIT/interpreter interchange and a full filesystem. Never import a state across forks without validation.
5. **Measure the display and audio pipeline.** Start with two buffers and native 240×160. Compare three buffers, optional aspect fit, cache sizes, dual-core rendering and adaptive skipping on identical scenes. Keep the emulator and audio running during skipped drawing. The existing display task runs on core 1 at priority 6 and queues DMA. Its message is consumed before `lcd_sync()`. Count changed frames after the last transfer finishes, separate from submissions. Physical glass refresh needs independent observation. Validate PCM pacing against the 59.73 Hz target because Cau’s bench defines `OVERCLOCK_60FPS`.
6. **Add app-local diagnostics.** Report guest frames/s, rendered frames/s, completed LCD updates/s, percentage of 59.73 Hz, per-core load when available, internal and PSRAM free/minimum/largest block, JIT mode and fallback reason, audio underruns and ROM hits, misses, bytes and worst read latency. Add optional completion or underrun counters in `components/retro-go/rg_display.c`, `drivers/display/ili9341.h` and the active audio driver only if needed. Compile instrumentation out of existing apps. Compare overlay on and off.
7. **Integrate only after sizing.** `launcher/main/applications.c` already registers `gba` against `gbsp`, and `launcher/main/images.c` contains the background. Restrict the current `gba zip` filter to raw GBA for the prototype. The presence check looks only for a partition label. Verify the image before exposing it. Add opt-in app selection and hard size/overlap checks in `rg_tool.py` and a separate proposed layout. Leave `retro-core/link-cable-partitions.csv`, legacy defaults and all existing partitions intact until a migration is approved.
8. **Validate on hardware only with separate authorization.** Verify the particular board’s wiring, live table, storage and restorable backups first. Use repeatable FireRed and Emerald boot, overworld, battle, transition, save and resume scenes from matching user-provided material. Record region, ROM revision, frame rates, frame times, underruns, memory minima and thermal/power stability on each panel. Require sustained full guest speed and at least 30 delivered updates/s during changing gameplay. Exercise switching to and from every existing emulator, brightness, volume, link caps, Crystal trade/battle persistence, lost-link recovery and reconnect. Repeat the 26 simulator cases with the intended fixtures.

**Review gate.** No emulator integration, partition edit, firmware deployment or remote push has been made. The next decision is whether to authorize an isolated Cau frontend prototype, starting with a verified SD-capable configuration. Any physical write remains a separate decision.

### Repeating the isolated checks

Use a separate build directory or checkout for each SDK. The 5.5.5 installation requires its own `IDF_TOOLS_PATH` and the matching export script. The mirror pins above identify the source versions. These are build-only commands from each clone's root.

```sh
# Cau
bash test/gbahost/build.sh
(cd test/gbajit-test && GBAJIT=1 idf.py -B build55 -DIDF_TARGET=esp32s3 -DSDKCONFIG="$PWD/build55/sdkconfig" build)

# Shirian
python rg_tool.py --target esp32-s3-n16r8-ili9341 build gbsp
idf.py -C gbsp/components/gpsp/core/tests/xtensa-jit -DIDF_TARGET=esp32s3 build
```

Use the QEMU machine and PSRAM settings in Cau’s `test/gbajit-test/run.sh`. The experiments used virtual flash files exclusively. The hash results require the same synthetic ROM and state. The SDK, clones, generated probes, QEMU logs and binary copies are temporary workstation artifacts outside Git.
