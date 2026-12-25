#include "gblink.h"
#include <string.h>

#define MAGIC 0x4C42
#define VERSION 2
#define NEVER 0x40000000
#define QUEUE_LEN 16 // power of two

enum { PKT_HELLO = 1, PKT_XFER, PKT_REPLY, PKT_REFUSE, PKT_CLOCK };

typedef struct __attribute__((packed))
{
    uint16_t magic;
    uint8_t version, type;
    uint32_t node;    // sender, random at every boot
    uint32_t seq;     // XFER/REPLY/REFUSE: byte number. HELLO: game id
    uint32_t clock;   // XFER/CLOCK: the master's emulated time. HELLO: node id of the peer we are talking to (0 = none)
    uint8_t data;     // XFER/REPLY: the byte. HELLO/CLOCK: 1 = follow my clock, 0 = run freely
} pkt_t;

volatile uint32_t gblink_rx_head, gblink_rx_tail;
bool gblink_has_request;
uint32_t gblink_clock, gblink_deadline; // our emulated time, and when gblink_sync() must run next

static pkt_t queue[QUEUE_LEN];
static gblink_port_t port;
static gblink_stats_t stats;
static uint32_t my_id, my_game, peer_id;
static uint32_t last_heard, last_hello;
static uint32_t peer_hello;             // when the peer's last HELLO arrived
static uint32_t loss;                   // smoothed share of the peer's HELLOs that went missing, 0-1024
static uint32_t tx_seq;                 // last byte number we sent as master
static uint32_t rx_seq;                 // last byte number we accepted as slave
static pkt_t last_answer;               // repeated if the peer missed it
static uint8_t request;                 // byte the peer is clocking into us
static bool leading;                    // we are the master and bytes are flowing
static uint32_t last_byte, clock_sent;  // leading: our clock at the last byte, and when we last told it
static bool following;                  // the peer is leading: don't run past its clock
static uint32_t follow_until;           // following: the peer's clock, converted to ours
static uint32_t clock_offset;           // following: our clock minus the peer's
static uint32_t answer_seq;             // our XFER that is waiting for an answer, 0 = none
static int answer;                      // -2 = none yet
static uint32_t rtt_us;                 // smoothed round trip, sets the resend delay

// Resend soon enough to hide a lost packet, but not before a normal answer had time to arrive
static uint32_t retry_us(void)
{
    uint32_t us = rtt_us * 2 + 4000;
    return us < GBLINK_RETRY_MIN_US ? GBLINK_RETRY_MIN_US : us > GBLINK_RETRY_MAX_US ? GBLINK_RETRY_MAX_US : us;
}

static void send_pkt(uint8_t type, uint32_t seq, uint32_t clock, uint8_t data)
{
    pkt_t p = {MAGIC, VERSION, type, my_id, seq, clock, data};
    if (type == PKT_REPLY || type == PKT_REFUSE)
        last_answer = p;
    stats.sent++;
    port.send(port.ctx, &p, sizeof(p));
}

static void send_hello(void)
{
    last_hello = port.now_us(port.ctx);
    send_pkt(PKT_HELLO, my_game, peer_id, leading);
}

static void reset_peer(uint32_t id)
{
    peer_id = id;
    rx_seq = 0;
    loss = 0;
    gblink_has_request = leading = following = false;
    gblink_deadline = gblink_clock + NEVER;
    memset(&last_answer, 0, sizeof(last_answer));
}

void gblink_init(const gblink_port_t *p, uint32_t node_id, uint32_t game_id)
{
    port = *p;
    my_id = node_id ? node_id : 1;
    my_game = game_id;
    tx_seq = answer_seq = 0;
    rtt_us = 4000;
    gblink_rx_head = gblink_rx_tail = 0;
    memset(&stats, 0, sizeof(stats));
    reset_peer(0);
    send_hello();
}

void gblink_stop(void)
{
    reset_peer(0);
    gblink_rx_tail = gblink_rx_head;
}

void gblink_on_packet(const void *data, size_t len)
{
    const uint32_t head = gblink_rx_head;
    pkt_t p;
    if (len != sizeof(p))
        return;
    memcpy(&p, data, sizeof(p));
    if (p.magic != MAGIC || p.version != VERSION)
        return;
    if (head - __atomic_load_n(&gblink_rx_tail, __ATOMIC_ACQUIRE) >= QUEUE_LEN)
    {
        stats.overflows++; // same as a lost packet, the sender repeats it
        return;
    }
    queue[head % QUEUE_LEN] = p;
    __atomic_store_n(&gblink_rx_head, head + 1, __ATOMIC_RELEASE);
}

static void handle(const pkt_t *p)
{
    if (p->node == my_id)
        return;
    if (p->type == PKT_HELLO)
    {
        // Only pair with the same ROM, and never let a third console replace a live peer
        if (p->seq != my_game || (peer_id && peer_id != p->node) || (p->clock && p->clock != my_id))
            return;
        last_heard = port.now_us(port.ctx);
        if (!peer_id)
        {
            reset_peer(p->node);
            send_hello(); // answer at once so both sides connect together
        }
        else
        {
            // HELLOs come at a steady rate, so a gap tells how many were lost
            uint32_t missed = (last_heard - peer_hello + GBLINK_HELLO_US / 4) / GBLINK_HELLO_US;
            for (uint32_t i = 1; i < missed && i < 8; i++)
                loss += (1024 - loss) / 16;
            loss -= loss / 16;
        }
        peer_hello = last_heard;
        if (!p->data)
            following = false;
        return;
    }
    if (p->node != peer_id)
        return;

    stats.received++;
    last_heard = port.now_us(port.ctx);

    if (p->type == PKT_XFER)
    {
        if (p->seq == rx_seq) // we already have this byte: the peer didn't get our answer yet
        {
            stats.duplicates++;
            if (!gblink_has_request && last_answer.seq == p->seq)
            {
                stats.sent++;
                port.send(port.ctx, &last_answer, sizeof(last_answer));
            }
            return;
        }
        if ((int32_t)(p->seq - rx_seq) < 0)
        {
            stats.duplicates++; // late copy of an older byte
            return;
        }
        rx_seq = p->seq;
        if (answer_seq) // both sides drive the clock, neither can receive
        {
            stats.collisions++;
            send_pkt(PKT_REFUSE, p->seq, 0, 0);
            return;
        }
        if (!following)
            clock_offset = gblink_clock - p->clock;
        following = true;
        leading = false;
        follow_until = p->clock + clock_offset;
        request = p->data;
        gblink_has_request = true;
    }
    else if (p->type == PKT_CLOCK && following)
    {
        if ((int32_t)(p->clock + clock_offset - follow_until) > 0)
            follow_until = p->clock + clock_offset;
        following = p->data;
    }
    else if ((p->type == PKT_REPLY || p->type == PKT_REFUSE) && answer_seq && p->seq == answer_seq)
    {
        answer = p->type == PKT_REPLY ? p->data : -1;
    }
}

static void refuse(void)
{
    gblink_has_request = following = false;
    stats.refused++;
    send_pkt(PKT_REFUSE, rx_seq, 0, 0);
}

static void process_queue(void)
{
    while (gblink_rx_tail != __atomic_load_n(&gblink_rx_head, __ATOMIC_ACQUIRE))
    {
        pkt_t p = queue[gblink_rx_tail % QUEUE_LEN];
        __atomic_store_n(&gblink_rx_tail, gblink_rx_tail + 1, __ATOMIC_RELEASE);
        handle(&p);
    }
}

bool gblink_connected(void)
{
    return peer_id != 0;
}

int gblink_loss(void)
{
    return loss * 100 / 1024;
}

void gblink_frame(void)
{
    process_queue();
    uint32_t now = port.now_us(port.ctx);
    if (peer_id && now - last_heard > GBLINK_TIMEOUT_US)
    {
        stats.timeouts++;
        reset_peer(0);
    }
    if (now - last_hello >= GBLINK_HELLO_US)
        send_hello();
}

int gblink_exchange(uint8_t data)
{
    process_queue();
    if (!peer_id)
        return -1;

    if (gblink_has_request) // the peer started clocking first and we never listened
    {
        stats.collisions++;
        refuse();
    }
    following = false;

    const uint32_t start = port.now_us(port.ctx);
    const uint32_t retry = retry_us();
    uint32_t last_send = start;
    bool resent = false, keep_going = true;
    answer = -2;
    answer_seq = ++tx_seq;
    send_pkt(PKT_XFER, answer_seq, gblink_clock, data);

    while (answer == -2)
    {
        uint32_t now = port.now_us(port.ctx);
        if (now - last_heard > GBLINK_TIMEOUT_US || !keep_going)
        {
            stats.timeouts++;
            reset_peer(0);
            answer = -1;
            break;
        }
        if (now - last_send >= retry)
        {
            stats.resends++;
            resent = true;
            last_send = now;
            send_pkt(PKT_XFER, answer_seq, gblink_clock, data);
        }
        keep_going = port.wait(port.ctx, retry - (now - last_send), now - start);
        process_queue();
    }
    answer_seq = 0;
    leading = answer >= 0;
    last_byte = clock_sent = gblink_clock;
    gblink_deadline = gblink_clock + (leading ? GBLINK_CLOCK_STEP : NEVER);

    uint32_t took = port.now_us(port.ctx) - start;
    if (!resent && answer >= 0) // a resent message can't be timed: which copy was answered?
        rtt_us = (rtt_us * 7 + took) / 8;
    else if (resent && rtt_us < GBLINK_RETRY_MAX_US / 2)
        rtt_us += rtt_us / 16 + 50; // back off, or a radio slower than the delay would never be measured
    stats.exchanges++;
    stats.total_exchange_us += took;
    if (took > stats.max_exchange_us)
        stats.max_exchange_us = took;
    return answer;
}

// We've caught up with the master's clock: wait until it moves on or sends a byte
static void wait_for_master(void)
{
    const uint32_t start = port.now_us(port.ctx);
    while (following && !gblink_has_request && (int32_t)(gblink_clock - follow_until) >= 0)
    {
        uint32_t now = port.now_us(port.ctx);
        if (now - last_hello >= GBLINK_HELLO_US)
            send_hello();
        if (now - last_heard > GBLINK_TIMEOUT_US || !port.wait(port.ctx, 20000, now - start))
        {
            stats.timeouts++;
            reset_peer(0);
        }
        process_queue();
    }
}

int gblink_sync(bool listening, uint8_t data)
{
    int received = -1;
    process_queue();

    if (leading && gblink_clock - clock_sent >= GBLINK_CLOCK_STEP)
    {
        leading = gblink_clock - last_byte < GBLINK_HOT;
        clock_sent = gblink_clock;
        send_pkt(PKT_CLOCK, 0, gblink_clock, leading);
    }

    if (following)
        wait_for_master();

    const int32_t late = gblink_clock - follow_until;
    if (gblink_has_request && late >= 0)
    {
        if (listening)
        {
            gblink_has_request = false;
            stats.served++;
            send_pkt(PKT_REPLY, rx_seq, 0, data);
            received = request;
            if (late > 512) // The game made the byte wait. Keep that distance, or the next byte would come too soon
            {
                clock_offset += late;
                follow_until = gblink_clock;
            }
        }
        else if (late > GBLINK_GRACE)
        {
            refuse();
        }
    }

    gblink_deadline = following ? follow_until : gblink_clock + NEVER;
    if (leading)
        gblink_deadline = clock_sent + GBLINK_CLOCK_STEP;
    return received;
}

const gblink_stats_t *gblink_stats(void)
{
    return &stats;
}
