// Game Boy link cable over a lossy datagram radio (ESP-NOW, see retro-core/main/link_radio.c).
//
// One Game Boy clocks the cable (the "master", SC=0x81), the other waits (SC=0x80). For each byte the
// master sends XFER and blocks until the other side answers.
//
// Games expect both consoles to advance at the same speed: if the slave got ahead while the master waits for the
// radio, handshakes would fall apart. So while bytes are flowing the master also broadcasts its emulated clock, and
// the slave never runs past it. Every byte then arrives at the same emulated moment as over a real cable.
//
// All state lives in the emulation thread; only gblink_on_packet() may be called from another thread or core
// (single producer).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GBLINK_RETRY_MIN_US 8000   // resend an unanswered message after this long (adapts to the radio)
#define GBLINK_RETRY_MAX_US 60000
#define GBLINK_TIMEOUT_US 3000000  // report the link as lost after hearing nothing for this long
#define GBLINK_HELLO_US   250000   // announce ourselves / keepalive

// Emulated time, in fixed-speed cycles
#define GBLINK_FRAME      35112
#define GBLINK_CLOCK_STEP (GBLINK_FRAME / 2)  // how often the master tells its clock
#define GBLINK_HOT        (GBLINK_FRAME * 60) // stop keeping the clocks together this long after the last byte
#define GBLINK_GRACE      GBLINK_FRAME        // how long a byte may wait for the slave's game to start listening

typedef struct
{
    void (*send)(void *ctx, const void *data, size_t len); // fire and forget, may be lost
    uint32_t (*now_us)(void *ctx);
    // Sleep until a packet arrives or us elapsed. waited_us is how long this byte has been blocking so far:
    // it can be long if the other player opened a menu. Return false to give up and drop the peer.
    bool (*wait)(void *ctx, uint32_t us, uint32_t waited_us);
    void *ctx;
} gblink_port_t;

typedef struct
{
    uint32_t sent, received, exchanges, served, resends, duplicates, refused, collisions, timeouts, overflows;
    uint32_t max_exchange_us;
    uint64_t total_exchange_us;
} gblink_stats_t;

void gblink_init(const gblink_port_t *port, uint32_t node_id, uint32_t game_id);
void gblink_stop(void);                                    // unplug: behave as if there's no cable
bool gblink_connected(void);
int  gblink_loss(void);                                    // percentage of the peer's recent messages that got lost
void gblink_frame(void);                                   // call once per emulated frame
void gblink_on_packet(const void *data, size_t len);       // call from the radio receive callback
int  gblink_exchange(uint8_t data);                        // master: 0-255, or -1 for "no cable"
int  gblink_sync(bool listening, uint8_t data);            // slave: byte clocked in by the peer, or -1 for none
const gblink_stats_t *gblink_stats(void);

extern volatile uint32_t gblink_rx_head, gblink_rx_tail;
extern bool gblink_has_request;
extern uint32_t gblink_clock, gblink_deadline;

// Call as emulated time passes, and call gblink_sync() when it returns true
static inline bool gblink_tick(int cycles)
{
    gblink_clock += cycles;
    return gblink_has_request || gblink_rx_head != gblink_rx_tail || (int32_t)(gblink_clock - gblink_deadline) >= 0;
}
