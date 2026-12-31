/* the port's settings panel: Select opens it on the title, in the menus and
 * in play, and never in an event or a movie. while it shows, the game is
 * frozen inside native_vsync, whose loop each host runs:
 *
 *     uint32_t held = native_pad_held();
 *     while (sa1_panel_vsync(held)) {
 *         (count and wait out a vsync, as native_vsync does)
 *         held = native_pad_poll();
 *         ADXT_ExecServer();
 *         if (native_panel_draw && !native_panel_draw(sa1_panel_view())) {
 *             sa1_panel_abort();
 *             break;
 *         }
 *     }
 *
 * in play, Select first asks the game's own pause (port_pause_request): the
 * stage's Start test takes the ask at the frame's end, after any end of the
 * act. the game runs PANEL_PAUSE_VSYNCS meanwhile, so its pause screen shows,
 * and the panel then opens only if the stage is paused; else it is refused.
 * the panel closes on Circle or Select, and leaves the game's pause screen up.
 *
 * where native_panel_graphics is set (the Vita), the panel has the tabs Display, Graphics, Controls, VMU and Saves (saves.h). DLC
 * (downloads.h) is there too where the player has any, and a development build puts Debug (debug.h) ahead of them. it opens on the first, R goes to the next and L back. the game,
 * frozen, never sees those presses. Graphics and Controls edit copies of
 * port_filter and port_controls, which the close keeps where they changed.
 * the held word it takes is the pad unmapped (native_pad_unmapped): the
 * mapping never moves the panel's own buttons */
#ifndef SA1_PANEL_H
#define SA1_PANEL_H

#include <stdint.h>

/* the vsyncs the game runs between its pause and the panel's opening */
#define PANEL_PAUSE_VSYNCS 30
#define PANEL_ROWS 10
#define PANEL_TABS 7

enum panel_page { PAGE_DEBUG, PAGE_DISPLAY, PAGE_GRAPHICS, PAGE_CONTROLS, PAGE_VMU, PAGE_DOWNLOADS, PAGE_SAVES };

struct filter_choice;
struct controls;
struct hud_choice;
struct saves_view;

/* what the panel shows: its tabs and the one shown, its rows' labels and
 * values, the cursor's row, and a line of help */
struct panel_view {
    const char *title;
    int tabs, tab;
    const char *tab_name[PANEL_TABS];
    enum panel_page page; /* the shown tab's */
    int rows, cursor;
    const char *label[PANEL_ROWS], *value[PANEL_ROWS];
    int bar[PANEL_ROWS]; /* -1, or 0-100 drawn as a bar */
    int fixed[PANEL_ROWS]; /* 1 where Left and Right don't change the row */
    const struct filter_choice *graphics; /* the panel's working choice, for the preview */
    /* the Controls tab's working choice, and the cursor's input: a row is an
     * enum control_button, and past them the reset */
    const struct controls *controls;
    int column;
    const struct saves_view *saves; /* the Saves tab's, in place of the rows */
    const struct hud_choice *hud; /* the VMU tab's working choice, to show over the picture. null on the others */
    int placing; /* 1 while the player puts the VMU's screen somewhere: it, its corners and the hint alone show */
    const char *note[2]; /* lines under the rows, or null: about the cursor's, and one that may warn */
    int warns;
    const char *hint;
};

/* 1 where the panel has its Graphics, Controls and Saves tabs: the Vita, whose runner sets it,
 * and a PC play run with --panel_graphics 1, for the tests. 0 elsewhere */
extern int native_panel_graphics;

/* a vsync of the panel, with the first pad's held word: Shinobi's PDD_DGT
 * bits and the port's (native.h's PAD_PORT_SELECT). it returns 1 while the
 * game must stay frozen, and 0 where it runs on */
int sa1_panel_vsync(uint32_t port_and_dc_held);
/* the panel as it stands, for a host to draw */
const struct panel_view *sa1_panel_view(void);
/* 1 from Select to the panel's opening: what lies over the game leaves the picture, which the panel then shows clean */
int sa1_panel_opening(void);
/* the width of the game's picture on the screen, which the VMU's place goes by. a host sets it */
extern int native_picture_width;
/* a host's draw of the frozen picture with the panel over it, at each vsync
 * the panel holds the game. it returns 0 when it cannot draw at all (the
 * host then aborts the panel); a vsync it skips still returns 1. null where
 * nothing draws it, as on the PC */
extern int (*native_panel_draw)(const struct panel_view *view);
/* closes the panel at once, as Circle does: a host that cannot draw it (its
 * draw returned 0) must not leave the game frozen with nothing to see */
void sa1_panel_abort(void);
/* the music stream's feeder (engine/sa1/sound.c), which keeps the ring fed
 * while the game, which calls it each frame, is frozen */
void ADXT_ExecServer(void);

#endif
