// Runs two consoles in lockstep on a shared virtual clock, joined by a simulated ESP-NOW radio with delay,
// jitter, loss and duplicates. Same seed = same run.
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"

#define LOOKAHEAD_US 200.0 // how far one console may run ahead; must stay below the minimum radio delay
#define MAXPKT 256
typedef struct { double at; int len; uint8_t data[250]; } packet_t;
typedef struct { int id; double t, next, skew, frame_end; bool done; int barrier; packet_t air[MAXPKT]; int nair; void (*deliver)(const void *, size_t); sim_core_main_t run; sim_args_t args; int rc; } console_t;

static console_t C[2];
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv[2] = {PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER};
static int turn;
static double delay_us = 1200, jitter_us = 600, loss = 0, dup = 0, busy = 0.6, limit_s = 1200, cut_s = 0, cut_len = 0;
static uint64_t rng = 1;
static long n_sent, n_lost;

static double rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (rng >> 11) / 9007199254740992.0; }

static void hand_over(console_t *c)
{
    console_t *o = &C[!c->id];
    pthread_mutex_lock(&mx);
    turn = o->id;
    pthread_cond_signal(&cv[o->id]);
    while (turn != c->id) pthread_cond_wait(&cv[c->id], &mx);
    pthread_mutex_unlock(&mx);
}
static void deliver(console_t *c)
{
    for (;;)
    {
        int best = -1;
        c->next = 1e18;
        for (int i = 0; i < c->nair; i++) if (best < 0 || c->air[i].at < c->air[best].at) best = i;
        if (best < 0) return;
        if (c->air[best].at > c->t) { c->next = c->air[best].at; return; }
        packet_t p = c->air[best];
        c->air[best] = c->air[--c->nair];
        c->deliver(p.data, p.len);
    }
}
static void settle(console_t *c)
{
    if (c->t >= c->next) deliver(c);
    while (!C[!c->id].done && c->t > C[!c->id].t + LOOKAHEAD_US) hand_over(c);
}
// Like the real thing, a console computes a frame in a burst (busy = share of real time) and then sleeps
static void tick(void *x, int cycles) { console_t *c = x; c->t += cycles * 0.476837 * (1 + c->skew) * busy; if (c->t >= c->next || c->t > C[!c->id].t + LOOKAHEAD_US) settle(c); }
static void pace(void *x)
{
    console_t *c = x;
    c->frame_end = fmax(c->frame_end + 35112 * 0.476837 * (1 + c->skew), c->t); // lost time isn't made up
    while (c->t < c->frame_end)
    {
        c->t = fmin(c->frame_end, c->t + LOOKAHEAD_US);
        settle(c);
    }
}
static bool barrier(void *x, int id) { console_t *c = x; if (c->barrier < id) c->barrier = id; return C[!c->id].barrier >= id || C[!c->id].done; }
static bool stop(void *x) { return ((console_t *)x)->t > limit_s * 1e6; }

static void put(console_t *to, const void *d, size_t len, double at)
{
    if (to->nair == MAXPKT || to->done) return;
    packet_t *p = &to->air[to->nair++];
    p->at = at; p->len = len; memcpy(p->data, d, len);
    if (at < to->next) to->next = at;
}
static void radio_send(void *x, const void *d, size_t len)
{
    console_t *c = x, *o = &C[!c->id];
    if (len > 250) { fprintf(stderr, "packet too big for ESP-NOW\n"); exit(1); }
    n_sent++;
    bool cut = cut_len && c->t > cut_s * 1e6 && c->t < (cut_s + cut_len) * 1e6;
    if (cut || rnd() < loss) { n_lost++; return; }
    double at = c->t + delay_us - jitter_us * log(1 - rnd());
    put(o, d, len, at);
    if (rnd() < dup) put(o, d, len, at + 300 + rnd() * 20000);
}
static uint32_t radio_now(void *x) { return (uint32_t)(uint64_t)((console_t *)x)->t; }
static bool radio_wait(void *x, uint32_t us, uint32_t waited_us)
{
    console_t *c = x, *o = &C[!c->id];
    double end = c->t + us + 1;
    while (c->t < end)
    {
        if (c->next <= c->t) { deliver(c); return true; }
        double to = fmin(end, c->next);
        if (!o->done) to = fmin(to, o->t + LOOKAHEAD_US);
        if (to > c->t) c->t = to; else hand_over(c);
    }
    return true;
}
static void *thread(void *x)
{
    console_t *c = x;
    pthread_mutex_lock(&mx);
    while (turn != c->id) pthread_cond_wait(&cv[c->id], &mx);
    pthread_mutex_unlock(&mx);
    sim_host_t h = {c, tick, pace, barrier, stop};
    gblink_port_t p = {radio_send, radio_now, radio_wait, c};
    c->rc = c->run(&h, &p, &c->args);
    pthread_mutex_lock(&mx);
    c->done = true; turn = !c->id;
    pthread_cond_signal(&cv[!c->id]);
    pthread_mutex_unlock(&mx);
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc < 6) { fprintf(stderr, "usage: %s rom red.sram blue.sram script outprefix [key=value ...]\n  delay jitter (us) loss dup (0-1) skew (ppm) seed offset (frames) limit (s) cut cutlen (s) busy (0-1)\n", argv[0]); return 1; }
    int offset = 7; double skew = 40;
    for (int i = 6; i < argc; i++)
    {
        char k[32]; double v;
        if (sscanf(argv[i], "%31[^=]=%lf", k, &v) != 2) continue;
        if (!strcmp(k, "delay")) delay_us = v; else if (!strcmp(k, "jitter")) jitter_us = v;
        else if (!strcmp(k, "loss")) loss = v; else if (!strcmp(k, "dup")) dup = v;
        else if (!strcmp(k, "skew")) skew = v; else if (!strcmp(k, "busy")) busy = v; else if (!strcmp(k, "seed")) rng = (uint64_t)v * 2654435761u + 1;
        else if (!strcmp(k, "offset")) offset = v; else if (!strcmp(k, "limit")) limit_s = v;
        else if (!strcmp(k, "cut")) cut_s = v; else if (!strcmp(k, "cutlen")) cut_len = v;
    }
    if (delay_us <= LOOKAHEAD_US) delay_us = LOOKAHEAD_US + 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    char dir[1024]; snprintf(dir, sizeof dir, "%s", argv[0]); *(strrchr(dir, '/') ?: dir) = 0;
    pthread_t th[2];
    for (int i = 0; i < 2; i++)
    {
        char so[1200]; snprintf(so, sizeof so, "%s/core%d.dylib", *dir ? dir : ".", i);
        void *lib = dlopen(so, RTLD_NOW | RTLD_LOCAL);
        if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
        C[i] = (console_t){.id = i, .next = 1e18, .skew = i ? skew / 1e6 : 0};
        C[i].run = (sim_core_main_t)dlsym(lib, "sim_core_main");
        C[i].deliver = (void (*)(const void *, size_t))dlsym(lib, "gblink_on_packet");
        C[i].args = (sim_args_t){argv[1], argv[2 + i], argv[4], argv[5], i ? "BLUE" : "RED", 1000 + i, i ? offset : 0};
    }
    for (int i = 0; i < 2; i++) pthread_create(&th[i], NULL, thread, &C[i]);
    for (int i = 0; i < 2; i++) pthread_join(th[i], NULL);
    printf("radio: %ld packets, %ld lost | simulated %.0f s | exit %d %d\n", n_sent, n_lost, fmax(C[0].t, C[1].t) / 1e6, C[0].rc, C[1].rc);
    return C[0].rc | C[1].rc;
}
