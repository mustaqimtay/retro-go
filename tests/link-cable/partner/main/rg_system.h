// The little that link_radio.c needs from Retro-Go
#pragma once
#include <esp_timer.h>
#include <stdio.h>
#define RG_LOGI(fmt, ...) printf(fmt "\n", ##__VA_ARGS__)
#define RG_LOGE(fmt, ...) printf("ERROR: " fmt "\n", ##__VA_ARGS__)
#define rg_system_timer() esp_timer_get_time()
