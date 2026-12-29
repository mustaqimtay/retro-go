// SPDX-License-Identifier: GPL-2.0-or-later
// Plays a real cartridge from scripted input. play.py supplies the host files
// through QEMU semihosting, so the cartridge never enters the flash image.
#include "engine.h"
#include "esp_vfs.h"
#include <errno.h>

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); abort(); } } while (0)

#define SHOT_BYTES (240 * 160 * 2) // the core's buffer has a spare line

enum { SYS_READ = 3, SYS_WRITE = 4, SYS_OPEN = 5, SYS_CLOSE = 6, SYS_LSEEK = 19 };
static char bounce[8192]; // internal RAM, shared with the host
static int rom, shots;
static off_t rom_bytes;
static unsigned total;
void gbsp_display_poll(void) {}

static int __attribute__((noinline)) host(int call, int a, int b, int c)
{
    register int r2 asm("a2") = call, r3 asm("a3") = a, r4 asm("a4") = b, r5 asm("a5") = c;
    asm volatile("simcall" : "+r"(r2), "+r"(r3) : "r"(r4), "r"(r5) : "memory");
    return r2;
}

// O_RDONLY and O_WRONLY are the same on every host. play.py creates the output files.
static int host_open(const char *name, bool write)
{
    strcpy(bounce, name);
    int fd = host(SYS_OPEN, (int)bounce, write, 0);
    CHECK(fd >= 0);
    return fd;
}

static size_t host_read(int fd, void *dst, size_t size)
{
    size_t done = 0;
    while (done < size)
    {
        int n = host(SYS_READ, fd, (int)bounce, MIN(size - done, sizeof(bounce)));
        CHECK(n >= 0);
        if (!n)
            break;
        memcpy((u8 *)dst + done, bounce, n);
        done += n;
    }
    return done;
}

static void host_write(int fd, const void *src, size_t size)
{
    for (size_t done = 0; done < size;)
    {
        int n = MIN(size - done, sizeof(bounce));
        memcpy(bounce, (const u8 *)src + done, n);
        CHECK(host(SYS_WRITE, fd, (int)bounce, n) == n);
        done += n;
    }
}

// Every 50th read fails, and like FatFs the file then stays unreadable until it is reopened.
static unsigned reads;
static bool broken;
static int open_rom(const char *name, int flags, int mode) { broken = false; return 0; }
static int close_rom(int fd) { return 0; }
static off_t seek_rom(int fd, off_t off, int whence) { return host(SYS_LSEEK, rom, off, whence); }
static ssize_t read_rom(int fd, void *dst, size_t size)
{
    if (broken || ++reads % 50 == 0)
    {
        broken = true;
        errno = EIO;
        return -1;
    }
    return host_read(rom, dst, size);
}
static int stat_rom(int fd, struct stat *st)
{
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG;
    st->st_size = rom_bytes;
    return 0;
}

static uint16_t buttons(const char *names)
{
    static const char keys[] = "ABTSUDLR"; // T is Select, S is Start
    static const uint32_t bits[] = {RG_KEY_A, RG_KEY_B, RG_KEY_SELECT, RG_KEY_START,
                                    RG_KEY_UP, RG_KEY_DOWN, RG_KEY_LEFT, RG_KEY_RIGHT};
    uint32_t mask = 0;
    for (; *names; names++)
    {
        const char *key = strchr(keys, *names);
        CHECK(key);
        mask |= bits[key - keys];
    }
    return gba_buttons(mask, 2);
}

static void play(int frames, uint16_t mask, bool tap)
{
    static s16 pcm[2048];
    for (int i = 0; i < frames; i++)
    {
        // Draw every other frame like the app under load, and always the last.
        gba_frame(!tap || i % 24 < 6 ? mask : 0, (i & 1) || i == frames - 1);
        CHECK(sound_read_samples(pcm, 1024) > 0);
        total++;
    }
}

static unsigned screen(void)
{
    return rg_crc32(0, (u8 *)gba_screen_pixels, SHOT_BYTES);
}

void app_main(void)
{
    static char script[8192];
    int fd = host_open("script.txt", false);
    CHECK(host_read(fd, script, sizeof(script)) < sizeof(script));
    host(SYS_CLOSE, fd, 0, 0);
    shots = host_open("shots.raw", true);
    rom = host_open("rom.gba", false);
    rom_bytes = host(SYS_LSEEK, rom, 0, SEEK_END);
    static const esp_vfs_t vfs = {
        .open = open_rom, .close = close_rom, .lseek = seek_rom,
        .read = read_rom, .fstat = stat_rom,
    };
    ESP_ERROR_CHECK(esp_vfs_register("/rom", &vfs, NULL));
    u8 *snapshot = heap_caps_calloc(1, GBA_STATE_MEM_SIZE, MALLOC_CAP_SPIRAM);
    gba_screen_pixels = heap_caps_calloc(1, GBA_SCREEN_BUFFER_SIZE, MALLOC_CAP_SPIRAM);
    CHECK(snapshot && gba_screen_pixels);

    char *next, *line = strtok_r(script, "\n", &next);
    CHECK(line);
    bool jit = !strcmp(line, "jit");
    CHECK(gba_start("/rom/game.gba", jit) && dynarec_enable == jit);
    while ((line = strtok_r(NULL, "\n", &next)))
    {
        char command[8], arg[24] = "", keys[8] = "";
        CHECK(sscanf(line, "%7s %23s %7s", command, arg, keys) >= 1);
        if (!strcmp(command, "hold") || !strcmp(command, "tap"))
            play(atoi(arg), buttons(keys), command[0] == 't');
        else if (!strcmp(command, "shot"))
        {
            host_write(shots, gba_screen_pixels, SHOT_BYTES);
            printf("SHOT %s %08x frame %u\n", arg, screen(), total);
        }
        else if (!strcmp(command, "clean")) // the app has nothing to write to the card
            CHECK(!gamepak_backup_dirty);
        else if (!strcmp(command, "save"))
        {
            CHECK(gamepak_backup_dirty);
            gamepak_backup_dirty = 0;
            fd = host_open("save.bin", true);
            host_write(fd, gamepak_backup, sizeof(gamepak_backup));
            host(SYS_CLOSE, fd, 0, 0);
        }
        else if (!strcmp(command, "load"))
        {
            fd = host_open("save.bin", false);
            CHECK(host_read(fd, gamepak_backup, sizeof(gamepak_backup)) == sizeof(gamepak_backup));
            host(SYS_CLOSE, fd, 0, 0);
        }
        else if (!strcmp(command, "state")) // the same frames must follow a restored state
        {
            gba_save_state(snapshot);
            play(120, 0, false);
            unsigned crc = screen();
            reset_gba();
            play(60, 0, false);
            CHECK(screen() != crc && gba_load_state(snapshot));
            play(120, 0, false);
            CHECK(screen() == crc);
        }
        else
            CHECK(!"unknown command");
    }
    CHECK(dynarec_enable == jit);
    CHECK(gbsp_read_errors > 0 && gbsp_read_errors == reads / 50);
    printf("GBA PLAYED %u frames\n", total);
    fflush(stdout);
}
