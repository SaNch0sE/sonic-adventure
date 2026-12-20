/* the port's settings panel's rules and state (panel.h). each host's
 * native_vsync calls sa1_panel_vsync once a vsync, and holds the game in its
 * loop while it returns 1. the panel acts on presses: a button's edge from
 * one call to the next, so a Select that closes it and stays held opens it no
 * more */
#include <ninja.h>
#include <shinobi.h>
#include <stdio.h>

/* main.h declares the game's main, which returns nothing */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmain-return-type"
#include "main.h"
#pragma clang diagnostic pop
#include "native.h"
#include "panel.h"
#include "sa1.h"
#include "stage/stage.h"
#include "system/port.h"

enum panel_state { PANEL_CLOSED, PANEL_PAUSING, PANEL_OPEN };

enum { ROW_ASPECT, ROWS };

static const char *const aspects[] = {"4:3 (original)", "16:9"};
#define ASPECTS (int)(sizeof aspects / sizeof aspects[0])

int (*native_panel_draw)(const struct panel_view *view);

static enum panel_state state;
static uint32_t last_held;
static unsigned long opened_at, pausing_at;
static int paused;
static int aspect, aspect_at_open;
static struct panel_view shown = {
    .title = "Settings",
    .rows = ROWS,
    .label = {"Aspect ratio"},
    .hint = "Left/Right: change   Circle/Select: close",
};

/* the title and the menus after it, where the panel opens at once. a movie
 * may play in either, and refuses it */
static int in_menus(void)
{
    return game_mode == GAME_MODE_TITLE || game_mode == GAME_MODE_MENU ||
           game_mode == GAME_MODE_MENU_RUN;
}

/* a stage's play, where the stage's step runs and stage_mode is its own, as
 * frame_vsync's test of the acts' hooks has it */
static int in_stage(void)
{
    return game_mode == GAME_MODE_ACTION || game_mode == GAME_MODE_FIELD ||
           game_mode == GAME_MODE_TRIAL;
}

static void open_panel(void)
{
    state = PANEL_OPEN;
    opened_at = native_vsyncs;
    aspect = aspect_at_open = port_toggles[TOGGLE_WIDE] ? 1 : 0;
    shown.cursor = ROW_ASPECT;
    fprintf(stderr, "panel: open (%s)\n", paused ? "pause" : "menu");
}

static void close_panel(void)
{
    int changed = aspect != aspect_at_open;

    state = PANEL_CLOSED;
    if (changed) {
        sa1_wide_set(aspect);
        if (sa1_wide_changed) {
            sa1_wide_changed(aspect);
        }
    }
    fprintf(stderr, "panel: closed after %lu vsyncs, aspect %s (%s)\n",
            native_vsyncs - opened_at, aspect ? "16:9" : "4:3",
            changed ? "changed" : "kept");
    if (paused) {
        fprintf(stderr, "panel: stage_paused %d\n", stage_paused() ? 1 : 0);
    }
}

/* Select on a closed panel: open it in the menus, ask the pause in play, and
 * refuse it elsewhere: in events, movies, and where Start couldn't pause */
static int ask_open(void)
{
    if (in_menus() && !sa1_movie_playing()) {
        paused = 0;
        open_panel();
        return 1;
    }
    if (in_stage() && !sa1_movie_playing() && port_pause_request()) {
        paused = 1;
        state = PANEL_PAUSING;
        pausing_at = native_vsyncs;
        fprintf(stderr, "panel: pause asked\n");
        return 0;
    }
    fprintf(stderr, "panel: refused\n");
    return 0;
}

/* a vsync of the wait for the game's pause, which the stage's Start test
 * takes at a frame's end. an end of the act, or Start that ends the pause
 * again, refuses the panel: it opens only over the game's pause screen. the
 * ask never outlives the wait */
static int pausing(void)
{
    if (!in_stage() || (!stage_paused() && !stage_in_play())) {
        port_pause_cancel();
        state = PANEL_CLOSED;
        fprintf(stderr, "panel: refused\n");
        return 0;
    }
    if (native_vsyncs - pausing_at < PANEL_PAUSE_VSYNCS) {
        return 0;
    }
    port_pause_cancel();
    if (!stage_paused() || sa1_movie_playing()) {
        state = PANEL_CLOSED;
        fprintf(stderr, "panel: refused\n");
        return 0;
    }
    open_panel();
    return 1;
}

int sa1_panel_vsync(uint32_t held)
{
    uint32_t press = held & ~last_held;

    last_held = held;
    switch (state) {
    case PANEL_CLOSED:
        return press & PAD_PORT_SELECT ? ask_open() : 0;
    case PANEL_PAUSING:
        return pausing();
    case PANEL_OPEN:
        break;
    }
    if (press & (PAD_PORT_SELECT | PDD_DGT_TB)) {
        close_panel();
        return 0;
    }
    if (press & PDD_DGT_KU) {
        shown.cursor = (shown.cursor + shown.rows - 1) % shown.rows;
    }
    if (press & PDD_DGT_KD) {
        shown.cursor = (shown.cursor + 1) % shown.rows;
    }
    if (shown.cursor == ROW_ASPECT) {
        if (press & PDD_DGT_KL) {
            aspect = (aspect + ASPECTS - 1) % ASPECTS;
        }
        if (press & PDD_DGT_KR) {
            aspect = (aspect + 1) % ASPECTS;
        }
    }
    return 1;
}

void sa1_panel_abort(void)
{
    if (state == PANEL_OPEN) {
        close_panel();
    }
}

const struct panel_view *sa1_panel_view(void)
{
    shown.value[ROW_ASPECT] = aspects[aspect];
    return &shown;
}
