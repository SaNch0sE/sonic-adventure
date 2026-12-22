/* the port's settings, kept in a small ini file the Vita reads at start and
 * the settings panel rewrites. [video] aspect is 4:3 or 16:9; [graphics]
 * holds the screen filter and its tuning, and [controls] what each input
 * gives (the Vita only uses them). lines the file holds besides these are kept as they are on a rewrite */
#ifndef SETTINGS_INI_H
#define SETTINGS_INI_H

#include "controls.h"
#include "filters.h"

struct port_settings {
    int wide; /* 0 is 4:3, 1 is 16:9 */
    struct filter_choice graphics;
    struct controls controls;
};

/* sets the defaults (4:3, filter Off, the pad's own controls), then reads path. returns 1 if the file was read,
 * 0 if it is missing */
int settings_ini_load(const char *path, struct port_settings *out);

/* writes the settings to path, through path.tmp and a rename, keeping every
 * other line. returns 1 on success */
int settings_ini_save(const char *path, const struct port_settings *s);

#endif
