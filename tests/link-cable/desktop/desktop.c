// Runs Retro-Go's real Game Boy app on a computer, menus included, with a scripted player.
// The radio is replaced by UDP between two processes on this machine. See test.sh.
#include <SDL2/SDL.h>
#include <arpa/inet.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#include <rg_system.h>
#include "../../../retro-core/main/link_radio.h"

static volatile uint32_t held;  // RG_KEY_* the scripted player is holding
static volatile long frame_count;

// ---- radio -------------------------------------------------------------------------------------------------
#include <gblink.h>
static int sock = -1;
static pthread_t rx_thread;
static pthread_mutex_t rx_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rx_cond = PTHREAD_COND_INITIALIZER;
static bool rx_flag;
static volatile bool muted; // script command "air off": nothing gets through

static struct sockaddr_in address(int port)
{
    return (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
}

// With LINK_TRACE set, every packet goes to trace.txt: time, frame, direction, type, byte number, data
static void trace(const char *dir, const uint8_t *p, size_t len)
{
    static FILE *f;
    uint32_t seq;
    if (len < 17 || !getenv("LINK_TRACE") || (!f && !(f = fopen("trace.txt", "w"))))
        return;
    setlinebuf(f);
    memcpy(&seq, p + 8, 4);
    if (p[3] != 1)
        fprintf(f, "%lld %ld %s %s %u %02x\n", rg_system_timer(), frame_count, dir, p[3] == 2 ? "XFER" : p[3] == 3 ? "REPLY" : "REFUSE", seq, p[16]);
}

static void *receive(void *arg)
{
    char data[256];
    int fd = sock, len;
    while ((len = recv(fd, data, sizeof(data), 0)) > 0)
    {
        if (muted)
            continue;
        usleep(1000); // about what the radio takes
        trace("<", (void *)data, len);
        gblink_on_packet(data, len);
        pthread_mutex_lock(&rx_lock);
        rx_flag = true;
        pthread_cond_signal(&rx_cond);
        pthread_mutex_unlock(&rx_lock);
    }
    return NULL;
}

bool link_radio_start(void)
{
    if (getenv("LINK_NO_RADIO"))
        return false;
    struct sockaddr_in a = address(atoi(getenv("LINK_PORT")));
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (bind(sock, (void *)&a, sizeof(a)) != 0)
        return false;
    pthread_create(&rx_thread, NULL, receive, NULL);
    printf("radio on\n");
    return true;
}

void link_radio_stop(void)
{
    struct sockaddr_in a = address(atoi(getenv("LINK_PORT")));
    sendto(sock, "", 0, 0, (void *)&a, sizeof(a)); // wakes up and ends the thread
    pthread_join(rx_thread, NULL);
    close(sock);
    printf("radio off\n");
}

void link_radio_send(const void *data, size_t len)
{
    trace(">", data, len);
    struct sockaddr_in a = address(atoi(getenv("LINK_PEER")));
    if (!muted && random() % 100 >= atoi(getenv("LINK_LOSS") ?: "0"))
        sendto(sock, data, len, 0, (void *)&a, sizeof(a));
}

void link_radio_wait(uint32_t us)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += us * 1000LL;
    ts.tv_sec += ts.tv_nsec / 1000000000;
    ts.tv_nsec %= 1000000000;
    pthread_mutex_lock(&rx_lock);
    if (!rx_flag)
        pthread_cond_timedwait(&rx_cond, &rx_lock, &ts);
    rx_flag = false;
    pthread_mutex_unlock(&rx_lock);
}

uint32_t link_radio_random(void) { return arc4random(); }

// ---- hooks, swapped in by build.sh ---------------------------------------------------------------------------
const Uint8 *desktop_keys(int *count)
{
    static const rg_keymap_kbd_t map[] = RG_GAMEPAD_KBD_MAP;
    static Uint8 keys[SDL_NUM_SCANCODES];
    for (size_t i = 0; i < RG_COUNT(map); i++)
        keys[map[i].src] = (held & map[i].key) != 0;
    *count = SDL_NUM_SCANCODES;
    return keys;
}

// The original rounds up to whole milliseconds, which makes games run at 70% speed
void desktop_sleep(uint32_t us) { nanosleep(&(struct timespec){us / 1000000, us % 1000000 * 1000}, NULL); }

static SDL_Surface *screen;
int desktop_present(SDL_Window *window) { screen = SDL_GetWindowSurface(window); return 0; }

// The input task notices a key a frame or two late, too late to walk an exact number of tiles. So the game also gets
// the scripted buttons directly. The menus only see them the normal way.
static volatile int game_pad;
void gnuboy_run(bool draw);
void gnuboy_set_pad(int pad);
void desktop_gnuboy_run(bool draw)
{
    gnuboy_set_pad(game_pad);
    gnuboy_run(draw);
    frame_count++;
    usleep(1500); // let the script react before the next frame
}

// ---- scripted player -----------------------------------------------------------------------------------------
static void run(int n) { for (long end = frame_count + n; frame_count < end;) usleep(200); }
static void hold_pad(int pad)
{
    static const uint32_t keys[] = {RG_KEY_RIGHT, RG_KEY_LEFT, RG_KEY_UP, RG_KEY_DOWN, RG_KEY_A, RG_KEY_B, RG_KEY_SELECT, RG_KEY_START, RG_KEY_MENU};
    uint32_t k = 0;
    for (int i = 0; i < 9; i++)
        if (pad & (1 << i)) k |= keys[i];
    held = k;
    game_pad = pad & 0xff;
}
static void shot(const char *n);
static bool desktop_command(const char *c);
#define LINK_DESKTOP
#define gnuboy_set_pad hold_pad
#include "../sim/core.c"

static void shot(const char *n)
{
    char p[600];
    snprintf(p, sizeof p, "%s%s_%s.bmp", prefix, n, name);
    usleep(60000);
    SDL_SaveBMP(screen, p);
}

static bool desktop_command(const char *c)
{
    char s[200], t[8]; int n; unsigned k;
    if (sscanf(c, "ms %d", &n) == 1) usleep(n * 1000);
    else if (sscanf(c, "key %x", &k) == 1) { hold_pad(k); usleep(120000); hold_pad(0); usleep(250000); } // works in menus, where no frames run
    else if (sscanf(c, "meet %d", &n) == 1) while (!sim->barrier(sim->ctx, n)) usleep(5000); // like sync, but also works in menus
    else if (sscanf(c, "air %7s", t) == 1) muted = !strcmp(t, "off");
    else if (sscanf(c, "expect link %d %d", &k, &n) == 2) // wait up to n ms for the link to be on or off
    {
        for (; n > 0 && gblink_connected() != k; n -= 10) usleep(10000);
        printf("[%s] expect link %d: %s\n", name, k, gblink_connected() == k ? "ok" : "FAILED");
    }
    else if (sscanf(c, "expect frames %199s", s) == 1) // is the game running or paused?
    {
        long before = frame_count;
        usleep(500000);
        printf("[%s] expect frames %s: %s\n", name, s, (frame_count - before > 3) == !strcmp(s, "running") ? "ok" : "FAILED");
    }
    else return false;
    return true;
}

static bool file_barrier(void *ctx, int id)
{
    char p[600];
    const char *names[] = {"RED", "BLUE"};
    snprintf(p, sizeof p, "%sbarrier%d_%s", prefix, id, name);
    fclose(fopen(p, "w"));
    snprintf(p, sizeof p, "%sbarrier%d_%s", prefix, id, names[!strcmp(name, "RED")]);
    return access(p, F_OK) == 0;
}
static bool never(void *ctx) { return false; }

static void *player(void *arg)
{
    static const sim_host_t host = {.barrier = file_barrier, .stop = never};
    sim = &host;
    prefix = getenv("LINK_OUT");
    name = getenv("LINK_NAME");
    int ret = play_script(getenv("LINK_SCRIPT"));
    printf("[%s] script done %d\n", name, ret);
    fflush(stdout);
    _exit(ret); // like switching off the power
}

void gbc_main(void);
int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 4096);
    rg_system_init(32000, NULL, NULL);
    pthread_t t;
    pthread_create(&t, NULL, player, NULL);
    gbc_main();
}
