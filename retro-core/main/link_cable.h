#pragma once
#include <stdbool.h>

// The "Link cable" entry of the game menu: finds another console by radio and plugs it into gnuboy's serial port.
// save_file is backed up before linking. reload_save restarts the game from save_file, after restoring that backup.
void link_cable_init(const char *save_file, void (*reload_save)(void));
bool link_cable_active(void);        // searching or connected
const char *link_cable_status(void); // short text for the game menu
void link_cable_menu(void);
void link_cable_frame(void);         // call after every emulated frame
void link_cable_idle(void);          // call regularly while the game is paused, or the other player will lose us
