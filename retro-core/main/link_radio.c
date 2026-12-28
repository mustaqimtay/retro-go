// ESP-NOW: talks directly to the other console, no router or network settings involved.
#if defined(GB_LINK) && defined(ESP_PLATFORM)
#include "link_radio.h"

#include <esp_event.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <esp_now.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <gblink.h>
#include <nvs_flash.h>
#include <rg_system.h>
#include <string.h>

#define CHANNEL 1
// In 0.25 dBm steps: 5 dBm instead of the default 20 dBm. At full power the peaks of a few hundred mA restart a console
// that runs on weak batteries. Both players sit close together, so the range isn't needed.
#define TX_POWER 20
#define TRY(x) if ((err = (x)) != ESP_OK) { RG_LOGE("%s = 0x%x", #x, err); goto fail; }

static const uint8_t broadcast[ESP_NOW_ETH_ALEN] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static TaskHandle_t emu_task;

// Runs in the Wi-Fi task. gblink filters out anything that isn't ours.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
static void on_receive(const esp_now_recv_info_t *info, const uint8_t *data, int len)
#else
static void on_receive(const uint8_t *mac, const uint8_t *data, int len)
#endif
{
    gblink_on_packet(data, len);
    xTaskNotifyGive(emu_task);
}

bool link_radio_start(void)
{
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_now_peer_info_t peer = {.channel = CHANNEL, .ifidx = WIFI_IF_STA, .encrypt = false};
    esp_err_t err;

    emu_task = xTaskGetCurrentTaskHandle();
    memcpy(peer.peer_addr, broadcast, sizeof(broadcast));
    cfg.nvs_enable = 0;
    // We only exchange tiny packets. The defaults are meant for fast downloads and need more internal memory
    cfg.static_rx_buf_num = 4;
    cfg.dynamic_rx_buf_num = 8;
    cfg.static_tx_buf_num = 6;
    cfg.mgmt_sbuf_num = 8;
    cfg.ampdu_rx_enable = 0;
    cfg.ampdu_tx_enable = 0;

    nvs_flash_init(); // Only used for radio calibration data, it works without
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) // It already exists the second time around
        return false;

    TRY(esp_wifi_init(&cfg));
    TRY(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    TRY(esp_wifi_set_mode(WIFI_MODE_STA));
    TRY(esp_wifi_start());
    TRY(esp_wifi_set_max_tx_power(TX_POWER)); // Only works after the start
    TRY(esp_wifi_set_ps(WIFI_PS_NONE)); // Power saving would add up to 100 ms per byte
    TRY(esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE));
    TRY(esp_now_init());
    TRY(esp_now_register_recv_cb(on_receive));
    TRY(esp_now_add_peer(&peer));
    RG_LOGI("Radio on. Internal memory left: %d KB", (int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    return true;
fail:
    link_radio_stop();
    return false;
}

void link_radio_stop(void)
{
    // Each of these just returns an error if that part wasn't started
    esp_now_deinit();
    esp_wifi_stop();
    esp_wifi_deinit();
}

// Broadcast frames get no radio-level acknowledgement, so gblink's own resends do that job.
// This keeps pairing trivial: consoles find each other without exchanging addresses.
void link_radio_send(const void *data, size_t len)
{
    esp_now_send(broadcast, data, len); // On failure (queue full) gblink simply resends
}

void link_radio_wait(uint32_t us)
{
    TickType_t ticks = pdMS_TO_TICKS(us / 1000);
    ulTaskNotifyTake(pdTRUE, ticks ? ticks : 1);
}

uint32_t link_radio_random(void)
{
    return esp_random();
}
#endif
