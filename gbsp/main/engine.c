// SPDX-License-Identifier: GPL-2.0-or-later
#include "engine.h"
#include "xjit_exec.h"

u32 idle_loop_target_pc = ~0U;
u32 translation_gate_target_pc[MAX_TRANSLATION_GATES], translation_gate_targets;
boot_mode selected_boot_mode = boot_game;
u32 skip_next_frame;
int sprite_limit = 1;
int dynarec_enable;
gbsp_memory_t *gbsp_memory;

static uint16_t keys;
static xj_exec_t jit;
extern u32 xt_exec_delta;
extern bool gbsp_render_start(void);
extern bool gbsp_rvram_alloc(void);

static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{
    return id == RETRO_DEVICE_ID_JOYPAD_MASK ? keys : 0;
}

// No transport or radio for GBA. Keep the gpSP serial interface separate from gnuboy.
void netpacket_poll_receive(void) {}
void netpacket_send(uint16_t client_id, const void *buf, size_t len) {}
void set_fastforward_override(bool fastforward) {}

static bool init_jit(void)
{
    if (!xj_exec_alloc_psram(&jit, ROM_TRANSLATION_CACHE_SIZE + RAM_TRANSLATION_CACHE_SIZE))
        return false;
    // Test both cache operations before publishing the first block.
    if (xj_exec_sync(&jit, 0, 64))
    {
        xj_exec_free(&jit);
        return false;
    }
    rom_translation_cache = jit.data;
    ram_translation_cache = jit.data + ROM_TRANSLATION_CACHE_SIZE;
    xt_exec_delta = jit.exec - (uintptr_t)jit.data;
    return true;
}

bool gba_start(const char *path, bool enable)
{
    gbsp_memory = heap_caps_calloc(1, sizeof(*gbsp_memory), MALLOC_CAP_SPIRAM);
    if (!gbsp_memory)
        return false;
    memset(gamepak_backup, 0xff, sizeof(gamepak_backup));
    libretro_supports_bitmasks = true;
    retro_set_input_state(input);
    if (!gbsp_render_start() || !gbsp_rvram_alloc())
        return false;
    dynarec_enable = enable && init_jit();
    init_gamepak_buffer();
    if (!gamepak_buffer_count && dynarec_enable)
    {
        // A fragmented heap can fit the executable cache but leave no ROM page pool.
        dynarec_enable = 0;
        xj_exec_free(&jit);
        rom_translation_cache = ram_translation_cache = NULL;
        init_gamepak_buffer();
    }
    if (!gamepak_buffer_count ||
        load_gamepak(NULL, path, FEAT_AUTODETECT, FEAT_DISABLE, SERIAL_MODE_DISABLED))
        return false;
    init_sound();
    reset_gba();
    return true;
}

uint16_t gba_buttons(uint32_t k, int shoulder_mode)
{
    if ((k & RG_KEY_SELECT) && shoulder_mode != 2)
    {
        unsigned l = shoulder_mode ? RG_KEY_UP : RG_KEY_LEFT;
        unsigned r = shoulder_mode ? RG_KEY_DOWN : RG_KEY_RIGHT;
        if (k & (l | r))
            k = (k & ~(l | r | RG_KEY_SELECT)) | (k & l ? RG_KEY_L : 0) | (k & r ? RG_KEY_R : 0);
    }
    static const struct { uint16_t key, id; } bindings[] = {
        {RG_KEY_UP, RETRO_DEVICE_ID_JOYPAD_UP}, {RG_KEY_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT},
        {RG_KEY_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN}, {RG_KEY_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT},
        {RG_KEY_SELECT, RETRO_DEVICE_ID_JOYPAD_SELECT}, {RG_KEY_START, RETRO_DEVICE_ID_JOYPAD_START},
        {RG_KEY_A, RETRO_DEVICE_ID_JOYPAD_A}, {RG_KEY_B, RETRO_DEVICE_ID_JOYPAD_B},
        {RG_KEY_L, RETRO_DEVICE_ID_JOYPAD_L}, {RG_KEY_R, RETRO_DEVICE_ID_JOYPAD_R},
    };
    uint16_t mask = 0;
    for (int i = 0; i < RG_COUNT(bindings); i++)
        if (k & bindings[i].key)
            mask |= 1u << bindings[i].id;
    return mask;
}

void gba_frame(uint16_t buttons, bool draw)
{
    keys = buttons;
    skip_next_frame = !draw;
    update_input();
    rumble_frame_reset();
    clear_gamepak_stickybits();
    if (dynarec_enable)
    {
        execute_arm_translate(execute_cycles);
        if (xt_give_up)
            dynarec_enable = 0;
    }
    else
        execute_arm(execute_cycles);
}
