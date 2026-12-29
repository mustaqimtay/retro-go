// SPDX-License-Identifier: GPL-2.0-or-later
// A sparse, original ARM/Thumb cartridge in a read-only VFS. No SD or ROM files.
#include "engine.h"
#include "esp_vfs.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); abort(); } } while (0)
#define ROM_BYTES (TEST_MIB << 20)

static u32 prefix[258], *code;
static off_t pos;
void gbsp_display_poll(void) {}

static void flash_byte(unsigned address_reg, unsigned value)
{
    *code++ = 0xe3a04000 | value;               // mov r4, #value
    *code++ = 0xe5c04000 | (address_reg << 16); // strb r4, [Rn]
}

static void flash_command(unsigned op, unsigned value)
{
    flash_byte(0, 0xaa);
    flash_byte(1, 0x55);
    flash_byte(0, op);
    flash_byte(2, value);
}

static void literal(unsigned regnum, unsigned value)
{
    static int next = 192;
    unsigned delta = (prefix + next - code - 2) * 4;
    *code++ = 0xe59f0000 | (regnum << 12) | delta;
    prefix[next++] = value;
}

static void cartridge(void)
{
    prefix[0] = 0xea00003e; // b 0x08000100
    // Exercise the title/code match for the two intended cartridge profiles.
    memcpy(prefix + 40, TEST_MIB == 16 ? "POKEMON FIREBPRE01\x96" : "POKEMON EMERBPEE01\x96", 19);
    code = prefix + 64;
    literal(0, 0x0e005555);
    literal(1, 0x0e002aaa);
    literal(2, 0x0e000000);
    literal(3, 0x02000000);
    flash_command(0xb0, 0);
    flash_command(0xa0, 0x35);
    flash_command(0xb0, 1);
    flash_command(0xa0, 0xa7);
    *code++ = 0xe5d24000; // ldrb r4, [r2]
    *code++ = 0xe5834004; // str r4, [r3, #4]
    flash_command(0xb0, 0);
    *code++ = 0xe5d24000;
    *code++ = 0xe5834008;
    literal(0, 0x08000000 + ROM_BYTES - 4);
    literal(1, 0x04000000);
    literal(4, 0x403);
    literal(5, 0x06000000);
    *code++ = 0xe1c140b0; // enable mode 3
    literal(6, 0x08000401);
    *code++ = 0xe12fff16; // bx r6
    prefix[256] = 0x601a6802; // Thumb loop copies the last ROM word to EWRAM
    prefix[257] = 0xe7fb802a; // and paints the first pixel
}

static int open_rom(const char *name, int flags, int mode) { pos = 0; return 0; }
static int close_rom(int fd) { return 0; }
static off_t seek_rom(int fd, off_t off, int whence)
{
    off_t base = whence == SEEK_SET ? 0 : whence == SEEK_END ? ROM_BYTES : pos;
    return pos = base + off;
}

static int stat_rom(int fd, struct stat *st)
{
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG;
    st->st_size = ROM_BYTES;
    return 0;
}

static ssize_t read_rom(int fd, void *dst, size_t size)
{
    if (pos < 0 || pos >= ROM_BYTES)
        return 0;
    size = MIN(size, (size_t)(ROM_BYTES - pos));
    memset(dst, 0, size);
    if (pos < sizeof(prefix))
        memcpy(dst, (u8 *)prefix + pos, MIN(size, sizeof(prefix) - pos));
    const u32 marker = 0x1fed0000 + TEST_MIB;
    for (int i = 0; i < 4; ++i)
    {
        off_t offset = ROM_BYTES - 4 + i - pos;
        if (offset >= 0 && offset < size)
            ((u8 *)dst)[offset] = marker >> (8 * i);
    }
    pos += size;
    return size;
}

static unsigned run_frames(void)
{
    static s16 pcm[2048];
    unsigned before = frame_counter, samples = 0;
    for (int i = 0; i < 5; i++)
    {
        gba_frame(0, i != 2);
        samples += sound_read_samples(pcm, 1024);
    }
    CHECK(frame_counter == before + 5 && samples > 0);
    CHECK(read_memory32(0x02000000) == 0x1fed0000 + TEST_MIB);
    CHECK(read_memory32(0x02000004) == 0xa7 && read_memory32(0x02000008) == 0x35);
    CHECK(gamepak_backup[0] == 0x35 && gamepak_backup[65536] == 0xa7);
    CHECK(gba_screen_pixels[0] != 0);
    return rg_crc32(0, (u8 *)gba_screen_pixels, 240 * 160 * 2);
}

static void eeprom_bits(unsigned value, int bits)
{
    while (bits--)
        write_eeprom(0, value >> bits & 1);
}

static void backup_flag(void)
{
    static const struct { u16 address, value; } identify[] = {
        {0x5555, 0xaa}, {0x2aaa, 0x55}, {0x5555, 0x90}, {0x5555, 0xaa}, {0x2aaa, 0x55}, {0x5555, 0xf0},
    }, program[] = {{0x5555, 0xaa}, {0x2aaa, 0x55}, {0x5555, 0xa0}, {0x1234, 0x77}};
    // Games identify the chip at every boot. That must not rewrite the save file.
    gamepak_backup_dirty = 0;
    for (int i = 0; i < RG_COUNT(identify); i++)
        write_backup(identify[i].address, identify[i].value);
    CHECK(!gamepak_backup_dirty);
    for (int i = 0; i < RG_COUNT(program); i++)
        write_backup(program[i].address, program[i].value);
    CHECK(gamepak_backup_dirty && gamepak_backup[0x1234] == 0x77);
    gamepak_backup_dirty = 0;
    eeprom_bits(0x3 << 7 | 5 << 1, 9); // read request for block 5
    CHECK(!gamepak_backup_dirty);
    for (int i = 0; i < 68; i++)
        read_eeprom();
    eeprom_bits(0x2 << 6 | 5, 8); // write request
    for (int i = 0; i < 64; i++)
    {
        gamepak_backup_dirty = 0; // the app may flush between bits
        eeprom_bits(i & 1, 1);
        CHECK(gamepak_backup_dirty);
    }
    eeprom_bits(0, 1);
    CHECK(gamepak_backup[40] == 0x55 && gamepak_backup[47] == 0x55);
}

void app_main(void)
{
    CHECK(gba_buttons(RG_KEY_SELECT | RG_KEY_LEFT, 0) == (1 << RETRO_DEVICE_ID_JOYPAD_L));
    CHECK(gba_buttons(RG_KEY_SELECT | RG_KEY_DOWN, 1) == (1 << RETRO_DEVICE_ID_JOYPAD_R));
    CHECK(gba_buttons(RG_KEY_SELECT | RG_KEY_LEFT, 2) ==
          ((1 << RETRO_DEVICE_ID_JOYPAD_SELECT) | (1 << RETRO_DEVICE_ID_JOYPAD_LEFT)));
    CHECK(!gba_buttons(RG_KEY_OPTION | RG_KEY_MENU, 0));
    cartridge();
    static const esp_vfs_t vfs = {
        .open = open_rom, .close = close_rom, .lseek = seek_rom,
        .read = read_rom, .fstat = stat_rom,
    };
    ESP_ERROR_CHECK(esp_vfs_register("/rom", &vfs, NULL));
    void *snapshot = heap_caps_calloc(1, GBA_STATE_MEM_SIZE, MALLOC_CAP_SPIRAM);
    gba_screen_pixels = heap_caps_calloc(3, GBA_SCREEN_BUFFER_SIZE, MALLOC_CAP_SPIRAM);
    CHECK(snapshot && gba_screen_pixels);
    CHECK(gba_start("/rom/test.gba", TEST_JIT));
    CHECK(flash_bank_cnt == FLASH_SIZE_128KB && serial_mode == SERIAL_MODE_DISABLED);
    printf("GBA %d MiB, cache %u MiB, free internal %u PSRAM %u\n", TEST_MIB,
           (unsigned)gamepak_buffer_count, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    CHECK(gamepak_buffer_count == 3 && gamepak_size == ROM_BYTES && gbsp_render_core1);
    CHECK(memory_map_read[0x08000000 >> 15] && dynarec_enable == TEST_JIT);
    unsigned crc = run_frames();
    CHECK(dynarec_enable == TEST_JIT && gbsp_page_faults > 0 && gamepak_backup_dirty);
    gba_save_state(snapshot);
    memset(ewram, 0, 12);
    CHECK(gba_load_state(snapshot) && read_memory32(0x02000004) == 0xa7);
    CHECK(run_frames() == crc);
    xt_give_up = TEST_JIT;
    gba_frame(0, true);
    CHECK(!dynarec_enable && run_frames() == crc);
    reset_gba();
    memset(gamepak_backup, 0xff, sizeof(gamepak_backup));
    CHECK(run_frames() == crc);
    CHECK(gba_load_state(snapshot) && run_frames() == crc);
    backup_flag();
    printf("GBA PASS %d MiB JIT %d CRC %08x\n", TEST_MIB, TEST_JIT, crc);
    fflush(stdout);
}
