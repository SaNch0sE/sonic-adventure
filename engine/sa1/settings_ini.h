/* the port's settings, kept in a small ini file the Vita reads at start and
 * the settings panel rewrites. [video] aspect is 4:3 or 16:9, and
 * fps 30 or 60 (60 where the machine keeps up); [graphics]
 * holds the screen filter and its tuning, and [controls] what each input
 * gives (the Vita only uses them). lines the file holds besides these are kept as they are on a rewrite */
#ifndef SETTINGS_INI_H
#define SETTINGS_INI_H

#include "controls.h"
#include "downloads.h"
#include "vmu.h"
#include "filters.h"

struct port_settings {
    int wide; /* 0 is 4:3, 1 is 16:9 */
    int fast; /* 0 is 30 fps, 1 is 60 where it fits */
    struct filter_choice graphics;
    struct controls controls;
    struct hud_choice hud;
    struct downloads_choice downloads;
};

/* sets the defaults (4:3, 30 fps, filter Off, the pad's own controls, a Chao's numbers shown and the VMU's screen not), then reads path. returns 1 if the file was read,
 * 0 if it is missing */
int settings_ini_load(const char *path, struct port_settings *out);

/* writes the settings to path, through path.tmp and a rename, keeping every
 * other line. returns 1 on success */
int settings_ini_save(const char *path, const struct port_settings *s);

#endif
