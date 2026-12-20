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
 * where native_panel_graphics is set (the Vita), the panel has two tabs: it
 * opens on Display, and R goes to Graphics, L back. the game, frozen, never
 * sees those presses. Graphics edits a copy of port_filter, which the close
 * keeps where it changed */
#ifndef SA1_PANEL_H
#define SA1_PANEL_H

#include <stdint.h>

/* the vsyncs the game runs between its pause and the panel's opening */
#define PANEL_PAUSE_VSYNCS 30
#define PANEL_ROWS 8

struct filter_choice;

/* what the panel shows: its tabs and the one shown, its rows' labels and
 * values, the cursor's row, and a line of help */
struct panel_view {
    const char *title;
    int tabs, tab;
    const char *tab_name[2];
    int rows, cursor;
    const char *label[PANEL_ROWS], *value[PANEL_ROWS];
    int bar[PANEL_ROWS]; /* -1, or 0-100 drawn as a bar */
    const struct filter_choice *graphics; /* the panel's working choice, for the preview */
    const char *hint;
};

/* 1 where the panel has its Graphics tab: the Vita, whose runner sets it,
 * and a PC play run with --panel_graphics 1, for the tests. 0 elsewhere */
extern int native_panel_graphics;

/* a vsync of the panel, with the first pad's held word: Shinobi's PDD_DGT
 * bits and the port's (native.h's PAD_PORT_SELECT). it returns 1 while the
 * game must stay frozen, and 0 where it runs on */
int sa1_panel_vsync(uint32_t port_and_dc_held);
/* the panel as it stands, for a host to draw */
const struct panel_view *sa1_panel_view(void);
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
