#pragma once
#include "common.h"

extern u8 gamepak_backup_dirty;
extern u32 gamepak_buffer_count;
extern u32 gbsp_page_faults, gbsp_page_max_us, gbsp_read_errors;
extern int xt_give_up;
extern int gbsp_render_core1;

bool gba_start(const char *path, bool jit);
uint16_t gba_buttons(uint32_t keys, int shoulder_mode);
void gba_frame(uint16_t buttons, bool draw);
void gbsp_display_poll(void);
