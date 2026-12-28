#ifdef GB_LINK
#include "shared.h"
#include "link_cable.h"
#include "link_radio.h"

#include <gblink.h>
#include <gnuboy.h>
#include <stdlib.h>

// A real cable accepts any pair of games (Crystal trades with Gold), so we don't compare them either
#define ANY_GAME 1
// The radio, screen and speaker together can be too much for the batteries, so the last two are capped while linked
#define LINK_MAX_BACKLIGHT 25
#define LINK_MAX_VOLUME 20
#define STALL_NOTICE_US 1000000 // tell the player why the game is frozen after this long

enum { ITEM_NONE, ITEM_BACK, ITEM_DISCONNECT, ITEM_RESTORE };
typedef enum { PAGE_SEARCHING, PAGE_CONNECTED, PAGE_LOST } page_t;

static const char *save_file;
static void (*reload_save)(void);
static const char *backup_result;
static char backup_file[RG_PATH_MAX + 8];
static bool have_backup;
static bool active;        // the radio is on
static bool was_connected; // to notice when the other player disappears
static bool stalled;       // the "waiting" notice is on screen
static bool give_up;       // the player asked to disconnect while the game was frozen

static void port_send(void *ctx, const void *data, size_t len)
{
    link_radio_send(data, len);
}

static uint32_t port_now(void *ctx)
{
    return (uint32_t)rg_system_timer();
}

// Called while the game waits for a byte from the other console. That's normally a few milliseconds, but it lasts
// for as long as the other player stays in a menu.
static bool port_wait(void *ctx, uint32_t us, uint32_t waited_us)
{
    link_radio_wait(us);
    if (waited_us < STALL_NOTICE_US)
        return true;

    rg_system_tick(0); // or we'd be reported as unresponsive
    if (!stalled)
    {
        stalled = true;
        rg_audio_set_mute(true);
        rg_gui_draw_message(_("Waiting for the other player...\nOpen the game menu to disconnect."));
    }
    if (rg_input_read_gamepad() & RG_KEY_MENU)
    {
        rg_input_wait_for_key(RG_KEY_ALL, false, 1000);
        give_up = true;
    }
    return !give_up;
}

static bool copy_file(const char *from, const char *to)
{
    void *data;
    size_t size;
    if (!rg_storage_read_file(from, &data, &size, 0))
        return false;
    bool success = rg_storage_write_file(to, data, size, 0);
    free(data);
    rg_storage_commit();
    return success;
}

static bool backup_save(void)
{
    have_backup = false;
    backup_result = _("None");
    int ret = gnuboy_save_sram(save_file, false);
    if (ret == -1 && !rg_storage_exists(save_file))
        return true; // This game has no save memory
    have_backup = ret == 0 && copy_file(save_file, backup_file);
    backup_result = have_backup ? _("Done") : _("Failed");
    return have_backup;
}

static void save_power(bool enable)
{
    rg_display_limit_backlight(enable ? LINK_MAX_BACKLIGHT : 100);
    rg_audio_limit_volume(enable ? LINK_MAX_VOLUME : 100);
}

static void stop(void)
{
    if (!active)
        return;
    active = was_connected = give_up = false;
    gblink_stop();
    link_radio_stop();
    save_power(false);
    RG_LOGI("Link cable off");
}

static bool start(void)
{
    rg_gui_draw_hourglass();
    if (!backup_save() && !rg_gui_confirm(_("Save backup failed"), _("Connect anyway?"), false))
        return false;
    save_power(true);
    rg_task_delay(100); // The backlight takes 50 ms to dim
    if (!link_radio_start())
    {
        save_power(false);
        rg_gui_alert(_("Link cable"), _("Could not start the radio."));
        return false;
    }
    const gblink_port_t port = {.send = port_send, .now_us = port_now, .wait = port_wait};
    gblink_init(&port, link_radio_random(), ANY_GAME);
    active = true;
    was_connected = give_up = false;
    RG_LOGI("Link cable on");
    return true;
}

static bool restore_backup(void)
{
    if (!rg_gui_confirm(_("Restore save backup?"),
            _("The game restarts from the\nsave made before linking.\nBoth players should do this,\nor a trade may be half done."), false))
        return false;
    stop();
    if (copy_file(backup_file, save_file))
        reload_save();
    else
        rg_gui_alert(_("Restore failed"), backup_file);
    return true;
}

static const char *signal_text(void)
{
    int loss = gblink_loss();
    return loss < 10 ? _("Good") : loss < 30 ? _("Fair") : _("Weak");
}

static size_t build_page(page_t page, rg_gui_option_t *o, const char **title)
{
    rg_gui_option_t *first = o;
    #define ITEM(id, label, value, flags) *o++ = (rg_gui_option_t){id, label, (char *)(value), flags, NULL}
    if (page == PAGE_SEARCHING)
    {
        *title = _("Link cable");
        ITEM(ITEM_NONE, _("Searching for player..."), NULL, RG_DIALOG_FLAG_MESSAGE);
        ITEM(ITEM_NONE, _("Open this menu on the\nother console too."), NULL, RG_DIALOG_FLAG_MESSAGE);
        ITEM(ITEM_NONE, " ", NULL, RG_DIALOG_FLAG_SKIP);
        ITEM(ITEM_DISCONNECT, _("Cancel"), NULL, RG_DIALOG_FLAG_NORMAL);
    }
    else if (page == PAGE_CONNECTED)
    {
        *title = _("Connected!");
        ITEM(ITEM_NONE, _("Signal"), signal_text(), RG_DIALOG_FLAG_MESSAGE);
        ITEM(ITEM_NONE, _("Save backup"), backup_result, RG_DIALOG_FLAG_MESSAGE);
        ITEM(ITEM_NONE, " ", NULL, RG_DIALOG_FLAG_SKIP);
        ITEM(ITEM_BACK, _("Back to game"), NULL, RG_DIALOG_FLAG_NORMAL);
        ITEM(ITEM_DISCONNECT, _("Disconnect"), NULL, RG_DIALOG_FLAG_NORMAL);
    }
    else
    {
        *title = _("Connection lost");
        ITEM(ITEM_NONE, _("The other player is gone."), NULL, RG_DIALOG_FLAG_MESSAGE);
        ITEM(ITEM_NONE, " ", NULL, RG_DIALOG_FLAG_SKIP);
        ITEM(ITEM_BACK, _("Keep waiting"), NULL, RG_DIALOG_FLAG_NORMAL);
        ITEM(ITEM_DISCONNECT, _("Disconnect"), NULL, RG_DIALOG_FLAG_NORMAL);
        if (have_backup)
            ITEM(ITEM_RESTORE, _("Restore save backup"), NULL, RG_DIALOG_FLAG_NORMAL);
    }
    #undef ITEM
    return o - first;
}

// Like rg_gui_dialog(), but the page follows the state of the connection
static int run_page(page_t page)
{
    rg_gui_option_t items[8];
    const char *title, *signal = NULL;
    size_t count = 0;
    int sel = -1;
    uint32_t keys = -1, keys_old; // -1: ignore what's held down when we open
    bool changed = true, redraw = true;

    while (true)
    {
        gblink_frame();
        bool connected = gblink_connected();
        if (connected && page == PAGE_LOST) // They're back, carry on
            return ITEM_BACK;
        if (connected != was_connected)
        {
            page = connected ? PAGE_CONNECTED : PAGE_LOST;
            was_connected = connected;
            changed = true;
        }

        if (changed)
        {
            count = build_page(page, items, &title);
            for (sel = 0; items[sel].arg == ITEM_NONE; sel++)
                continue;
            rg_display_force_redraw(); // The new page may be smaller than the old one
            rg_gui_draw_status_bars();
            changed = false;
            redraw = true;
        }
        if (page == PAGE_CONNECTED && signal != signal_text())
        {
            items[0].value = (char *)(signal = signal_text());
            redraw = true;
        }
        if (redraw)
            rg_gui_draw_dialog(title, items, count, sel);
        redraw = false;

        keys_old = keys;
        keys = rg_input_read_gamepad();
        uint32_t pressed = keys & ~keys_old;
        int result = ITEM_NONE;
        if (pressed & (RG_KEY_UP | RG_KEY_DOWN))
        {
            do
                sel = (sel + ((pressed & RG_KEY_UP) ? count - 1 : 1)) % count;
            while (items[sel].arg == ITEM_NONE);
            redraw = true;
        }
        else if (pressed & RG_KEY_A)
            result = items[sel].arg;
        else if (pressed & (RG_KEY_B | RG_KEY_MENU | RG_KEY_OPTION))
            result = page == PAGE_SEARCHING ? ITEM_DISCONNECT : ITEM_BACK;

        if (result != ITEM_NONE)
        {
            rg_input_wait_for_key(RG_KEY_ALL, false, 1000);
            if (result != ITEM_RESTORE || restore_backup())
                return result;
            changed = true;
        }

        rg_task_delay(20);
        rg_system_tick(0);
    }
}

static void open_page(page_t page)
{
    if (run_page(page) == ITEM_DISCONNECT)
        stop();
    rg_display_force_redraw();
}

void link_cable_init(const char *_save_file, void (*_reload_save)(void))
{
    save_file = _save_file;
    reload_save = _reload_save;
    snprintf(backup_file, sizeof(backup_file), "%s.link", save_file);
}

bool link_cable_active(void)
{
    return active;
}

const char *link_cable_status(void)
{
    return !active ? _("Off") : gblink_connected() ? _("On") : _("Waiting");
}

void link_cable_menu(void)
{
    if (active)
        open_page(gblink_connected() ? PAGE_CONNECTED : PAGE_LOST);
    else if (start())
        open_page(PAGE_SEARCHING);
}

void link_cable_frame(void)
{
    if (!active)
        return;

    gblink_frame();
    if (stalled)
    {
        stalled = false;
        rg_audio_set_mute(false);
        rg_display_force_redraw();
    }
    if (give_up)
        stop();
    else if (gblink_connected())
        was_connected = true;
    else if (was_connected)
    {
        rg_audio_set_mute(true);
        open_page(PAGE_LOST);
        rg_audio_set_mute(false);
    }
}

void link_cable_idle(void)
{
    if (active)
        gblink_frame();
}
#endif
