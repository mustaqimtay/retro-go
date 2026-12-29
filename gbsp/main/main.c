// SPDX-License-Identifier: GPL-2.0-or-later
#include "engine.h"
#include "files.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define GBA_FRAME_US 16743
#define GBA_SAMPLE_HZ 32768

extern const rg_font_t font_basic8x8;
extern uint32_t rg_display_completed_updates(void);
extern uint32_t rg_audio_underruns(void);
extern void (*gamepak_load_progress)(int);

static rg_app_t *app;
static rg_surface_t frames[3];
static rg_surface_t *pending, *last, *submitted;
static char *battery_path;
static bool ready, overlay, use_jit, armed, fallback;
static int shoulder_mode;
static int64_t dirty_since, last_write;
static bool warned;
static char metrics[4][64];
static unsigned drawn;
static struct {
    uint32_t magic, cartridge, crc;
    uint8_t bytes[GBA_STATE_MEM_SIZE];
} *state;

static bool save_battery(void)
{
    if (!ready || (!dirty_since && !gamepak_backup_dirty))
        return true;
    if (!gba_replace_backup(battery_path, gamepak_backup, sizeof(gamepak_backup)))
        return false;
    gamepak_backup_dirty = 0;
    dirty_since = 0;
    warned = false;
    return true;
}

static bool save_state(const char *path)
{
    if (!save_battery())
        return false;
    memset(state->bytes, 0, sizeof(state->bytes));
    gba_save_state(state->bytes);
    state->crc = rg_crc32(0, state->bytes, sizeof(state->bytes));
    return gba_write_file(path, state, sizeof(*state));
}

static bool load_state(const char *path)
{
    uint32_t id = state->cartridge;
    bool ok = gba_read_file(path, state, sizeof(*state)) &&
              state->magic == GBA_STATE_MAGIC && state->cartridge == id &&
              state->crc == rg_crc32(0, state->bytes, sizeof(state->bytes)) &&
              gba_load_state(state->bytes);
    state->magic = GBA_STATE_MAGIC;
    state->cartridge = id;
    if (ok)
        pending = NULL;
    return ok;
}

static bool reset(bool hard)
{
    if (!save_battery())
        return false;
    pending = NULL;
    reset_gba();
    return true;
}

static bool screenshot(const char *path, int w, int h)
{
    return last && rg_surface_save_image_file(last, path, w, h);
}

static void arm_recovery(bool value)
{
    armed = value;
    rg_settings_set_boolean(NS_FILE, "GbaJitTrying", value);
    rg_settings_commit();
}

static void event(int id, void *data)
{
    if (!ready)
        return;
    if (id == RG_EVENT_REDRAW && last)
    {
        pending = NULL;
        rg_display_submit(last, 0);
        submitted = last;
    }
    if (id == RG_EVENT_SHUTDOWN)
    {
        if (!save_battery())
            RG_LOGE("Cartridge save failed");
        if (armed)
            arm_recovery(false);
    }
}

static rg_gui_event_t option(rg_gui_option_t *o, rg_gui_event_t e)
{
    int delta = e == RG_DIALOG_PREV ? -1 : e == RG_DIALOG_NEXT ? 1 : 0;
    if (o->arg == 0)
    {
        if (delta)
        {
            use_jit = !use_jit;
            rg_settings_set_boolean(NS_FILE, "GbaJit", use_jit);
        }
        strcpy(o->value, use_jit ? "On" : "Off");
    }
    else if (o->arg == 1)
    {
        const char *labels[] = {"Sel+Left/Right", "Sel+Up/Down", "Off"};
        if (delta)
        {
            shoulder_mode = (shoulder_mode + delta + 3) % 3;
            rg_settings_set_number(NS_APP, "GbaLR", shoulder_mode);
        }
        strcpy(o->value, labels[shoulder_mode]);
    }
    else
    {
        if (delta)
        {
            overlay = !overlay;
            rg_settings_set_boolean(NS_APP, "GbaStats", overlay);
        }
        strcpy(o->value, overlay ? "On" : "Off");
    }
    return RG_DIALOG_VOID;
}

static void options(rg_gui_option_t *out)
{
    *out++ = (rg_gui_option_t){0, "JIT next boot", "-", RG_DIALOG_FLAG_NORMAL, option};
    *out++ = (rg_gui_option_t){1, "L/R", "-", RG_DIALOG_FLAG_NORMAL, option};
    *out++ = (rg_gui_option_t){2, "Performance", "-", RG_DIALOG_FLAG_NORMAL, option};
    *out = (rg_gui_option_t)RG_DIALOG_END;
}

// gpSP also polls every 32 lines. Only lend a complete, immutable surface.
void gbsp_display_poll(void)
{
    if (pending && rg_display_sync(false))
    {
        submitted = pending;
        pending = NULL;
        rg_display_submit(submitted, 0);
    }
}

static void draw_stats(uint16_t *dst)
{
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 30 && metrics[row][col]; col++)
        {
            // Basic 8 contains contiguous fixed-size ASCII glyphs from space.
            unsigned ch = metrics[row][col] - ' ';
            const uint8_t *bits = font_basic8x8.data + ch * 15 + 7;
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    dst[(row * 8 + y) * 240 + col * 8 + x] =
                        bits[y] & (128 >> x) ? (row ? 0xffff : 0x07ff) : 0;
        }
}

static void measure(int64_t now)
{
    static int64_t start;
    static unsigned ticks, completed, idle[2], misses;
    ++ticks;
    if (now - start < 1000000)
        return;
    unsigned dt = now - start, cpu[2];
    for (int i = 0; i < 2; ++i)
    {
        TaskStatus_t info;
        vTaskGetInfo(xTaskGetIdleTaskHandleForCore(i), &info, pdFALSE, eInvalid);
        unsigned t = info.ulRunTimeCounter;
        cpu[i] = 100 - MIN(100, (uint64_t)(t - idle[i]) * 100 / dt);
        idle[i] = t;
    }
    unsigned done = rg_display_completed_updates();
    float factor = 1000000.f / dt;
    snprintf(metrics[0], sizeof(metrics[0]), "EMU%.1f R%.1f LCD%.1f %d%%", ticks * factor, drawn * factor,
             (done - completed) * factor, (int)(ticks * factor * 100 / 59.7275f + 0.5f));
    snprintf(metrics[1], sizeof(metrics[0]), "CPU %u/%u%% RAM %uK PS %uK", cpu[0], cpu[1],
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    snprintf(metrics[2], sizeof(metrics[0]), "%s AUDIO DROP %u", dynarec_enable ? "JIT" : fallback ? "FALLBACK" : "INTERP",
             (unsigned)rg_audio_underruns());
    snprintf(metrics[3], sizeof(metrics[0]), "ROM %uM MISS %u MAX %ums ERR%u", (unsigned)gamepak_buffer_count,
             (unsigned)gbsp_page_faults - misses, (unsigned)gbsp_page_max_us / 1000, rg_storage_get_errors() + (unsigned)gbsp_read_errors);
    if (overlay)
        RG_LOGI("%s | %s | %s | %s", metrics[0], metrics[1], metrics[2], metrics[3]);
    misses = gbsp_page_faults;
    gbsp_page_max_us = 0;
    completed = done;
    ticks = drawn = 0;
    start = now;
}

static void progress(int percent)
{
    rg_system_tick(0);
}

static void fail(const char *message)
{
    if (armed)
        arm_recovery(false);
    rg_gui_alert("Game Boy Advance", message);
    rg_system_exit();
}

void app_main(void)
{
    const rg_handlers_t handlers = {.saveState = save_state, .loadState = load_state,
        .reset = reset, .screenshot = screenshot, .event = event, .options = options};
    app = rg_system_init(GBA_SAMPLE_HZ, &handlers, NULL);
    const char *path = app->romPath;
    if (strncmp(path, RG_BASE_PATH_ROMS "/gba/", strlen(RG_BASE_PATH_ROMS "/gba/")) ||
        !rg_extension_match(path, "gba") || strlen(path) + 32 > RG_PATH_MAX || strstr(path, "/../") ||
        strrchr(path, '/') - path >= 80)
        fail("Select a raw .gba file in /roms/gba.");
    if (!rg_settings_exists(NS_APP, "DispScaling"))
        rg_display_set_scaling(RG_DISPLAY_SCALING_OFF);
    shoulder_mode = (int)rg_settings_get_number(NS_APP, "GbaLR", 0);
    if (shoulder_mode < 0 || shoulder_mode > 2)
        shoulder_mode = 0;
    overlay = rg_settings_get_boolean(NS_APP, "GbaStats", false);
    use_jit = rg_settings_get_boolean(NS_FILE, "GbaJit", true);
    if (rg_settings_get_boolean(NS_FILE, "GbaJitTrying", false))
    {
        use_jit = false;
        rg_settings_set_boolean(NS_FILE, "GbaJit", false);
        arm_recovery(false);
        rg_gui_alert("JIT recovery", "Using interpreter. Re-enable JIT in Options.");
    }
    rg_gui_draw_message("Loading Game Boy Advance...");
    state = heap_caps_calloc(1, sizeof(*state), MALLOC_CAP_SPIRAM);
    if (!state)
        fail("PSRAM unavailable.");
    for (int i = 0; i < 3; i++)
    {
        frames[i] = (rg_surface_t){.width = 240, .height = 160, .stride = 480,
            .format = RG_PIXEL_565_LE, .data = heap_caps_calloc(1, GBA_SCREEN_BUFFER_SIZE, MALLOC_CAP_SPIRAM)};
        if (!frames[i].data)
            fail("Not enough PSRAM.");
    }
    gba_screen_pixels = frames[0].data;
    gamepak_load_progress = progress;
    if (use_jit)
        arm_recovery(true);
    if (!gba_start(path, use_jit))
        fail("Can't load ROM. Check card and file size.");
    if (!dynarec_enable && armed)
    {
        fallback = true;
        arm_recovery(false);
    }
    state->magic = GBA_STATE_MAGIC;
    state->cartridge = rg_crc32(gamepak_size, memory_map_read[0x08000000 >> 15], 192);
    battery_path = rg_emu_get_path(RG_PATH_SAVE_SRAM, path);
    if (!rg_storage_mkdir(rg_dirname(battery_path)) ||
        !gba_restore_backup(battery_path, gamepak_backup, sizeof(gamepak_backup)))
        fail("Cannot read 128 KiB save. Check the card.");
    ready = true;
    if ((app->bootFlags & RG_BOOT_RESUME) && !rg_emu_load_state(app->saveSlot))
        rg_gui_alert("Resume failed", "Starting cartridge normally.");
    RG_LOGI("GBA JIT=%d renderer=%d ROM cache=%u MiB", dynarec_enable, gbsp_render_core1, (unsigned)gamepak_buffer_count);

    static rg_audio_frame_t pcm[1024];
    bool skip = false, running_jit = dynarec_enable;
    int64_t boot = rg_system_timer();
    while (true)
    {
        uint32_t k = rg_input_read_gamepad();
        if (k & (RG_KEY_MENU | RG_KEY_OPTION))
        {
            pending = NULL;
            rg_display_sync(true);
            if (!save_battery())
                rg_gui_alert("Save failed", "Check SD space before exiting.");
            if (k & RG_KEY_MENU) rg_gui_game_menu();
            else rg_gui_options_menu();
            skip = false;
            continue;
        }
        int64_t start = rg_system_timer();
        gbsp_display_poll();
        bool draw = !skip;
        rg_surface_t *next = frames;
        while (next == pending || next == submitted)
            next++;
        gba_screen_pixels = next->data;
        gba_frame(gba_buttons(k, shoulder_mode), draw);
        if (draw)
        {
            if (overlay)
                draw_stats(next->data);
            drawn++;
            pending = last = next;
            gbsp_display_poll();
        }
        int work = rg_system_timer() - start;
        unsigned n = sound_read_samples((s16 *)pcm, RG_COUNT(pcm));
        rg_audio_submit(pcm, n);
        rg_system_tick(work);
        int64_t now = rg_system_timer();
        skip = draw && (pending || work > GBA_FRAME_US / app->speed);
        if (gamepak_backup_dirty)
        {
            if (!dirty_since)
                dirty_since = now;
            last_write = now;
            gamepak_backup_dirty = 0;
        }
        // Wait for a quiet period after multi-frame Flash programming. Bound
        // the delay for cartridges that continuously write SRAM.
        if (dirty_since && (now - last_write >= 1000000 || now - dirty_since >= 10000000) &&
            !save_battery())
        {
            dirty_since = last_write = now;
            if (!warned)
                rg_gui_alert("Save failed", "Check SD space. Will keep retrying.");
            warned = true;
        }
        if (running_jit && !dynarec_enable)
        {
            fallback = true;
            running_jit = use_jit = false;
            rg_settings_set_boolean(NS_FILE, "GbaJit", false);
            arm_recovery(false);
        }
        else if (armed && now - boot > 120000000)
            arm_recovery(false);
        measure(now);
    }
}
