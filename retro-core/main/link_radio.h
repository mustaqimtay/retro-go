#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Carries gblink's small packets between consoles. The radio is only powered between start and stop.
bool link_radio_start(void); // call from the emulation task: that task is the one woken by incoming packets
void link_radio_stop(void);
void link_radio_send(const void *data, size_t len); // may silently get lost
void link_radio_wait(uint32_t us);                  // sleep until a packet arrives or us elapsed
uint32_t link_radio_random(void);
