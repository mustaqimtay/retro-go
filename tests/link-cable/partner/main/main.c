// A stand-in for the other console, for testing one console's Link cable menu and radio range.
// Runs on any ESP32-S3 board, no screen or game needed. It uses the same protocol and radio code as the console.
// The console shows "Connected!" as with a real one. There's nobody to trade with though: if a game clocks bytes they
// are refused, as if the other player weren't at the Cable Club.
#include <gblink.h>
#include <link_radio.h>
#include <rg_system.h>

#define ANY_GAME 1             // same as link_cable.c
#define CYCLES_PER_SECOND 2097152 // same unit as GBLINK_FRAME

static void port_send(void *ctx, const void *data, size_t len) { link_radio_send(data, len); }
static uint32_t port_now(void *ctx) { return (uint32_t)rg_system_timer(); }
static bool port_wait(void *ctx, uint32_t us, uint32_t waited_us) { link_radio_wait(us); return true; }

void app_main(void)
{
    if (!link_radio_start())
    {
        printf("The radio didn't start\n");
        return;
    }
    const gblink_port_t port = {.send = port_send, .now_us = port_now, .wait = port_wait};
    gblink_init(&port, link_radio_random(), ANY_GAME);
    printf("Link partner ready\n");

    int64_t last = rg_system_timer(), last_frame = 0, last_print = 0;
    bool connected = false;
    while (true)
    {
        link_radio_wait(5000);
        int64_t now = rg_system_timer();
        if (gblink_tick((now - last) * CYCLES_PER_SECOND / 1000000))
        {
            gblink_sync(false, 0xFF);
            now = rg_system_timer(); // our clock stood still while we waited for the console's
        }
        last = now;
        if (now - last_frame >= 16743)
        {
            last_frame = now;
            gblink_frame();
        }
        if (gblink_connected() != connected || now - last_print >= 1000000)
        {
            const gblink_stats_t *s = gblink_stats();
            if (gblink_connected() != connected)
                printf("*** %s ***\n", connected ? "Disconnected" : "Connected");
            connected = gblink_connected();
            last_print = now;
            printf("%s loss=%d%% sent=%u refused=%u timeouts=%u\n", connected ? "connected" : "searching", gblink_loss(),
                   (unsigned)s->sent, (unsigned)s->refused, (unsigned)s->timeouts);
        }
    }
}
