// One simulated console: gnuboy + gblink + a tiny input script. Built as a dylib and loaded twice,
// because gnuboy keeps its state in globals. ../desktop reuses the script player with its own run() and shot().
#include <stdlib.h>
#include <string.h>
#include "gnuboy.h"
#include "hw.h"
#include "gblink.h"
#include "sim.h"

static const sim_host_t *sim;
static uint16_t fb[160 * 144];
static int16_t snd[32000 * 2];
static long frames;
static const char *prefix, *name;

#define WRAM(a) GB.rambanks[1][(a) & 0xfff]
enum { MAPG = 0xdcb5, MAPN, POSY, POSX, PARTY = 0xdcd7 };

#ifndef LINK_DESKTOP
void gblink_sim_tick(int cycles) { sim->tick(sim->ctx, cycles); }
static void vcb(void *b) {}
static void acb(void *b, size_t n) {}

static void run(int n)
{
    while (n-- > 0 && !sim->stop(sim->ctx))
    {
        gnuboy_run(true);
        gblink_frame();
        sim->pace(sim->ctx);
        frames++;
    }
}
#endif
static void press(int pad, int hold, int gap) { gnuboy_set_pad(pad); run(hold); gnuboy_set_pad(0); run(gap); }

static void step(char d, int n)
{
    int pad = d == 'U' ? 4 : d == 'D' ? 8 : d == 'L' ? 2 : 1, ok = 0;
    for (int i = 0; i < n; i++)
    {
        int x = WRAM(POSX), y = WRAM(POSY), m = WRAM(MAPN), k = 0;
        gnuboy_set_pad(pad);
        while (k < 40 && x == WRAM(POSX) && y == WRAM(POSY) && m == WRAM(MAPN))
            run(1), k++;
        gnuboy_set_pad(0);
        run(k < 40 ? 14 : 2);
        ok += k < 40;
    }
    printf("[%s] step %c %d/%d -> map %d/%d x=%d y=%d\n", name, d, ok, n, WRAM(MAPG), WRAM(MAPN), WRAM(POSX), WRAM(POSY));
}

#ifndef LINK_DESKTOP
static void shot(const char *n)
{
    char p[600];
    snprintf(p, sizeof p, "%s%s_%s.ppm", prefix, n, name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6 160 144 255\n");
    for (int i = 0; i < 160 * 144; i++)
    {
        uint16_t v = fb[i];
        uint8_t o[3] = {(v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3};
        fwrite(o, 3, 1, f);
    }
    fclose(f);
}
#endif

// Is this text on the game's screen? Reads wTilemap, so only text drawn as tiles is found.
static bool on_screen(const char *t)
{
    int n = strlen(t);
    for (int i = 0; i + n <= 20 * 18; i++)
    {
        int k = 0;
        for (; k < n; k++)
        {
            char c = t[k];
            int v = isupper((unsigned char)c) ? c - 'A' + 0x80 : islower((unsigned char)c) ? c - 'a' + 0xa0 : c == '?' ? 0xe6 : c == '!' ? 0xe7 : c == '.' ? 0xe8 : 0x7f;
            if (GB.rambanks[0][0x4a0 + i + k] != v) break;
        }
        if (k == n) return true;
    }
    return false;
}

static void info(void)
{
    const gblink_stats_t *s = gblink_stats();
    printf("[%s] frame %ld link=%d map %d/%d party(%d):", name, frames, gblink_connected(), WRAM(MAPG), WRAM(MAPN), WRAM(PARTY));
    for (int i = 0; i < WRAM(PARTY) && i < 6; i++) printf(" #%d", WRAM(PARTY + 1 + i));
    printf(" | bytes sent=%u served=%u refused=%u collisions=%u resends=%u dups=%u timeouts=%u avg=%.1fms max=%.1fms\n",
        s->exchanges, s->served, s->refused, s->collisions, s->resends, s->duplicates, s->timeouts,
        s->exchanges ? s->total_exchange_us / 1000.0 / s->exchanges : 0, s->max_exchange_us / 1000.0);
}

// Play link battle turns with the first move until the battle ends, printing HP as each console sees it.
static void battle(int max_turns)
{
    #define W0(a) GB.rambanks[0][(a) & 0xfff]
    for (int turn = 1; turn <= max_turns; turn++)
    {
        int tries = 0;
        while (!on_screen("FIGHT") && WRAM(0xd22d) && tries++ < 400)
        {
            if (on_screen("CANCEL")) press(8, 6, 24), press(0x10, 6, 40), press(0x10, 6, 60); // send out the next Pokemon
            else press(0x20, 6, 24);
        }
        if (!WRAM(0xd22d)) { printf("[%s] battle over, result=%d\n", name, WRAM(0xd0ee)); return; }
        run(30);
        while (!sim->barrier(sim->ctx, 100 + turn) && !sim->stop(sim->ctx)) run(1);
        printf("[%s] turn %d mine #%d hp=%d theirs #%d hp=%d\n", name, turn, W0(0xc62c), W0(0xc63c) << 8 | W0(0xc63d), WRAM(0xd206), WRAM(0xd216) << 8 | WRAM(0xd217));
        press(0x10, 6, 40); press(0x10, 6, 60);
    }
}

static int play_script(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 4;
    char l[256], s[200]; int n; unsigned p, q, r;
    while (fgets(l, sizeof l, f) && !sim->stop(sim->ctx))
    {
        if (l[0] == '#') continue;
        // lines starting with "RED:" / "BLUE:" run on one console only
        char *c = l, *colon = strchr(l, ':');
        if (colon && isupper((unsigned char)l[0])) { *colon = 0; const char *role = gblink_stats()->exchanges > gblink_stats()->served ? "MASTER" : "SLAVE"; if (strcmp(l, name) && strcmp(l, role)) continue; c = colon + 1; while (*c == ' ') c++; }
        if (sscanf(c, "step %c %d", s, &n) == 2) step(s[0], n);
        else if (sscanf(c, "shot %199s", s) == 1) shot(s);
        else if (sscanf(c, "save %199s", s) == 1) { char b[600]; snprintf(b, sizeof b, "%s%s_%s.sram", prefix, s, name); gnuboy_save_sram(b, false); }
        else if (sscanf(c, "mash %d %x", &n, &p) == 2) while (n--) press(p, 6, 24);
        else if (sscanf(c, "sync %d", &n) == 1) while (!sim->barrier(sim->ctx, n) && !sim->stop(sim->ctx)) run(1);
        else if (sscanf(c, "warp %d %d", &p, &q) == 2) { byte *w = cart.rombanks[0x6a] + 0x350; w[2] = 1; w[3] = p; w[4] = q; } // test only: re-aim Elm's lab door
        else if (sscanf(c, "wset %x %199s", &p, s) == 2) for (int i = 0; s[i * 2]; i++) { unsigned v; sscanf(s + i * 2, "%2x", &v); WRAM(p + i) = v; }
        else if (sscanf(c, "wget %x %d", &p, &n) == 2) { printf("[%s] %04x:", name, p); while (n--) printf(" %02x", WRAM(p++)); printf("\n"); }
        else if (sscanf(c, "until %x %x %d", &p, &q, &n) == 3) { while (n > 0 && WRAM(p) != q) run(1), n--; printf("[%s] until %04x=%02x: %s\n", name, p, q, WRAM(p) == q ? "ok" : "TIMED OUT"); }
        else if (sscanf(c, "mashto %x %x %x %d", &p, &q, &r, &n) == 4) { while (n-- > 0 && WRAM(p) != q) press(r, 6, 24); printf("[%s] mashto %04x=%02x: %s\n", name, p, q, WRAM(p) == q ? "ok" : "TIMED OUT"); }
        else if (sscanf(c, "text %d %199[^\n]", &n, s) == 2) { while (n > 0 && !on_screen(s)) run(1), n--; if (!on_screen(s)) printf("[%s] text '%s': TIMED OUT\n", name, s); }
        else if (sscanf(c, "battle %d", &n) == 1) battle(n);
        else if (!strncmp(c, "info", 4)) info();
#ifdef LINK_DESKTOP
        else if (desktop_command(c)) continue;
#endif
        else if (sscanf(c, "%d %x", &n, &p) == 2) press(p, n, 0);
    }
    fclose(f);
    return 0;
}

#ifndef LINK_DESKTOP
int sim_core_main(const sim_host_t *h, const gblink_port_t *port, const sim_args_t *a)
{
    sim = h; prefix = a->prefix; name = a->name;
    if (gnuboy_init(32000, GB_AUDIO_STEREO_S16, GB_PIXEL_565_LE, vcb, acb) < 0) return 2;
    gnuboy_set_framebuffer(fb);
    gnuboy_set_soundbuffer(snd, 32000);
    if (gnuboy_load_rom_file(a->rom) < 0) return 3;
    gnuboy_reset(true);
    if (gnuboy_load_sram(a->sram) < 0) printf("[%s] no save loaded\n", name);
    gnuboy_set_time(100, 10, 0, 0);
    gblink_init(port, a->node_id, cart.checksum);
    run(a->start_delay);

    if (play_script(a->script)) return 4;
    char b[600]; snprintf(b, sizeof b, "%sfinal_%s.sram", prefix, name); // what a power-off would leave behind
    gnuboy_save_sram(b, false);
    shot("final");
    return 0;
}
#endif
