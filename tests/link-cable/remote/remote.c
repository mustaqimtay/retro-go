// Lets a computer play on a board without screen or buttons. It reads the simulator's script commands
// (../sim/core.c) line by line from USB and answers each with "@ok". Used by the ...-remote target only, see remote.py.
#include <ctype.h>
#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hal/usb_serial_jtag_ll.h>
#include <rg_system.h>
#include <stdio.h>
#include <gnuboy.h>
#include <gblink.h>

static const rg_keymap_gpio_t buttons[] = RG_GAMEPAD_GPIO_MAP;
static TaskHandle_t task;
static volatile long frame_count;
static volatile int game_pad;

static void run(int n)
{
    for (long end = frame_count + n; frame_count < end;)
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50)); // woken by every frame. Waits while a menu is open
}

// Nothing is connected to the button pins, so pulling one low looks exactly like pressing it. That works in menus too,
// but takes a few frames to be noticed. The game gets the buttons directly, or walking an exact number of tiles fails.
static void hold_pad(int pad)
{
    static const uint32_t keys[] = {RG_KEY_RIGHT, RG_KEY_LEFT, RG_KEY_UP, RG_KEY_DOWN, RG_KEY_A, RG_KEY_B, RG_KEY_SELECT, RG_KEY_START, RG_KEY_SELECT | RG_KEY_START};
    uint32_t held = 0;
    game_pad = pad & 0xff;
    for (int i = 0; i < 9; i++)
        if (pad & (1 << i)) held |= keys[i];
    for (size_t i = 0; i < RG_COUNT(buttons); i++)
        gpio_set_pull_mode(buttons[i].num, held & buttons[i].key ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY);
}

static void shot(const char *n);
static bool desktop_command(const char *c);
#define LINK_DESKTOP
#define gnuboy_set_pad hold_pad
#include "../sim/core.c"
#undef gnuboy_set_pad

// The game's picture as hex, one line of pixels per line (RGB565, big endian). Retro-Go's menus aren't in it.
static void shot(const char *n)
{
    static const char hex[] = "0123456789abcdef";
    char line[160 * 4 + 1];
    for (int y = 0; y < 144; y++)
    {
        const uint8_t *p = (const uint8_t *)GB.video.buffer + y * 320;
        uint32_t sum = 0;
        for (int i = 0; i < 320; i++)
        {
            uint8_t v = p[i];
            sum = sum * 31 + v;
            line[i * 2] = hex[v >> 4];
            line[i * 2 + 1] = hex[v & 15];
        }
        line[640] = 0;
        printf("@px %d %08x %s\n", y, (unsigned)sum, line);
    }
}

static bool desktop_command(const char *c)
{
    int n; unsigned k;
    if (sscanf(c, "ms %d", &n) == 1) rg_task_delay(n);
    else if (sscanf(c, "key %x", &k) == 1) { hold_pad(k); rg_task_delay(120); hold_pad(0); rg_task_delay(250); } // works in menus
    else if (sscanf(c, "expect link %d %d", &k, &n) == 2) // wait up to n ms for the link to be on or off
    {
        for (; n > 0 && gblink_connected() != k; n -= 10) rg_task_delay(10);
        printf("[%s] expect link %d: %s\n", name, k, gblink_connected() == k ? "ok" : "FAILED");
    }
    else if (!strncmp(c, "screen", 6)) // the text on the game's screen
    {
        for (int y = 0; y < 18; y++)
        {
            char t[21] = {0};
            for (int x = 0; x < 20; x++)
            {
                int v = GB.rambanks[0][0x4a0 + y * 20 + x];
                t[x] = v >= 0x80 && v < 0x9a ? v - 0x80 + 'A' : v >= 0xa0 && v < 0xba ? v - 0xa0 + 'a' : v >= 0xf6 ? v - 0xf6 + '0'
                     : v == 0xe6 ? '?' : v == 0xe7 ? '!' : v == 0xe8 ? '.' : v == 0xed ? '>' : v == 0x7f ? ' ' : '~';
            }
            printf("@tx %s\n", t);
        }
    }
    else return false;
    return true;
}

static bool always(void *ctx, int id) { return true; }
static bool never(void *ctx) { return false; }

static void remote_task(void *arg)
{
    static const sim_host_t host = {.barrier = always, .stop = never};
    static char line[256];
    int len = 0;
    sim = &host;
    prefix = "/sd/";
    name = "BOARD";
    printf("@ready\n");
    while (true)
    {
        uint8_t c;
        if (!usb_serial_jtag_ll_read_rxfifo(&c, 1))
            rg_task_delay(10);
        else if (c != '\n')
            line[len < 255 ? len++ : 254] = c;
        else
        {
            line[len] = 0;
            len = 0;
            run_line(line);
            printf("@ok %s\n", line);
        }
    }
}

// main_gbc.c is built to call this in place of gnuboy_run()
void remote_gnuboy_run(bool draw)
{
    if (!task)
        xTaskCreatePinnedToCore(remote_task, "remote", 6 * 1024, NULL, 7, &task, 1); // above the display task, to react to a frame at once
    gnuboy_set_pad(game_pad);
    gnuboy_run(draw);
    frames = ++frame_count;
    xTaskNotifyGive(task);
    rg_usleep(500); // let the script react before the next frame
}
