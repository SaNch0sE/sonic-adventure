/* the port's settings panel's rules and state (panel.h). each host's
 * native_vsync calls sa1_panel_vsync once a vsync, and holds the game in its
 * loop while it returns 1. the panel acts on presses: a button's edge from
 * one call to the next, so a Select that closes it and stays held opens it no
 * more */
#include <ninja.h>
#include <shinobi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* main.h declares the game's main, which returns nothing */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmain-return-type"
#include "main.h"
#pragma clang diagnostic pop
#include "controls.h"
#include "vmu.h"
#include "debug.h"
#include "downloads.h"
#include "filters.h"
#include "native.h"
#include "panel.h"
#include "sa1.h"
#include "save/save.h"
#include "progress/emblem.h"
#include "saves.h"
#include "stage/stage.h"
#include "system/pad.h"
#include "system/port.h"
#include "words.h"

enum panel_state { PANEL_CLOSED, PANEL_PAUSING, PANEL_OPEN };

enum { ROW_ASPECT, ROW_RATE, DISPLAY_ROWS };
/* the VMU tab's */
enum { ROW_VMU, ROW_VMU_COLORS, ROW_VMU_VISIBLE, ROW_VMU_PLACE, ROW_STATS, ROW_VMU_RESET, VMU_ROWS };

/* a Graphics row's place in the tab: the filter, a tuning row (its
 * enum filter_row), or the reset */
enum { ROW_FILTER = -1, ROW_RESET = -2 };

/* the vsyncs after a close over the game's pause that its report waits */
#define WATCH_VSYNCS 10

static const char *const aspects[] = {TR("4:3 (original)"), "16:9"};
#define ASPECTS (int)(sizeof aspects / sizeof aspects[0])
static const char *const rates[] = {TR("30 fps (original)"), TR("60 fps")};

int (*native_panel_draw)(const struct panel_view *view);
int native_panel_graphics;
int native_picture_width = 960;

static enum panel_state state;
static enum panel_page pages[PANEL_TABS];
static uint32_t last_held;
static unsigned long opened_at, pausing_at;
static int paused;
static int aspect, aspect_at_open;
static int fast, fast_at_open;
static struct hud_choice hud; /* a copy of port_hud */
/* the DLC tab's copy of port_downloads, the files there are, and the voices with a row, under the event's */
static struct downloads_choice chosen;
static const struct downloads *found;
static int voice_row[DOWNLOAD_VOICES], voice_rows;
_Static_assert(1 + DOWNLOAD_VOICES <= PANEL_ROWS, "the DLC tab has too many rows");
/* while the VMU's screen is placed: what it was before, and where the finger holds it from its middle */
static struct hud_choice before_placing;
static int touching, grip_x, grip_y;
/* the Graphics tab's copy of port_filter, and what each of its rows shows */
static struct filter_choice work;
/* the Controls tab's copy of port_controls */
static struct controls mapping;
#define ROW_CONTROLS_CAMERA CONTROLS
#define ROW_CONTROLS_RESET (CONTROLS + 1)
#define CONTROLS_ROWS (CONTROLS + 2)
_Static_assert(CONTROLS_ROWS <= PANEL_ROWS, "the Controls tab has too many rows");
static int graphics_row[PANEL_ROWS];
static char numbers[PANEL_ROWS][8];
/* the game's L and R presses in the vsyncs after a close over its pause */
static int watch;
static uint32_t watched;
static struct panel_view shown = {
    .title = "Settings",
    .tabs = 1,
    .page = PAGE_DISPLAY,
    .rows = DISPLAY_ROWS,
    .label = {"Aspect ratio", "Frame rate"},
    .bar = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    .graphics = &work,
    .controls = &mapping,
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

/* the Graphics tab's rows for the working filter: the filter, its tuning
 * rows in their order and the reset. Off has the filter's row alone */
static int graphics_rows(void)
{
    int n = 0;

    graphics_row[n++] = ROW_FILTER;
    if (work.filter != FILTER_OFF) {
        for (int r = 0; r < TUNES; r++) {
            if (filter_has(work.filter, r)) {
                graphics_row[n++] = r;
            }
        }
        graphics_row[n++] = ROW_RESET;
    }
    return n;
}

/* the shown tab's rows, with the cursor kept on one of them */
static void lay_out(void)
{
    shown.page = pages[shown.tab];
    shown.rows = shown.page == PAGE_GRAPHICS ? graphics_rows()
                 : shown.page == PAGE_DEBUG  ? DEBUG_ROWS
                 : shown.page == PAGE_CONTROLS ? CONTROLS_ROWS
                 : shown.page == PAGE_SAVES ? 1
                 : shown.page == PAGE_VMU ? VMU_ROWS
                 : shown.page == PAGE_DOWNLOADS ? 1 + voice_rows
                                          : DISPLAY_ROWS;
    shown.hud = shown.page == PAGE_VMU ? &hud : NULL;
    shown.note[0] = shown.note[1] = NULL;
    if (shown.cursor >= shown.rows) {
        shown.cursor = shown.rows - 1;
    }
    if (shown.page == PAGE_DEBUG) {
        shown.hint = "L/R: tab   Up/Down: choose   Cross: do it   Circle/Select: close";
    } else if (shown.page == PAGE_CONTROLS) {
        shown.hint = tr("L/R: tab   D-pad: choose   Cross: set or clear   Circle/Select: close");
    } else if (shown.tabs == 1) {
        shown.hint = tr("Left/Right: change   Circle/Select: close");
    } else if (shown.placing) {
        shown.hint = tr("Touch to move, L(-) and R(+) to resize, X to confirm, O to cancel");
    } else if (shown.page == PAGE_VMU) {
        shown.hint = tr("L/R: tab   Left/Right: change   Cross: choose   Circle/Select: close");
    } else if (shown.page == PAGE_GRAPHICS) {
        shown.hint = tr("L/R: tab   Left/Right: change   Cross: reset   Circle/Select: close");
    } else {
        shown.hint = tr("L/R: tab   Left/Right: change   Circle/Select: close");
    }
}

static void close_panel(void);

static void switch_tab(int tab)
{
    static const char *const names[] = {"debug", "display", "graphics", "controls", "vmu", "downloads", "saves"};

    if (tab < 0 || tab >= shown.tabs) {
        return;
    }
    shown.tab = tab;
    shown.cursor = 0;
    shown.column = 0;
    lay_out();
    if (shown.page == PAGE_SAVES) {
        saves_open();
    }
    fprintf(stderr, "panel: tab %s\n", names[shown.page]);
}

static void open_panel(void)
{
    state = PANEL_OPEN;
    opened_at = native_vsyncs;
    aspect = aspect_at_open = port_toggles[TOGGLE_WIDE] ? 1 : 0;
    fast = fast_at_open = port_toggles[TOGGLE_FAST] ? 1 : 0;
    work = port_filter;
    mapping = port_controls;
    hud = port_hud;
    shown.title = tr("Settings");
    shown.tabs = 0;
    if (sa1_debug_on) {
        shown.tab_name[shown.tabs] = "Debug";
        pages[shown.tabs++] = PAGE_DEBUG;
    }
    shown.tab_name[shown.tabs] = tr("Display");
    pages[shown.tabs++] = PAGE_DISPLAY;
    if (native_panel_graphics) {
        shown.tab_name[shown.tabs] = tr("Graphics");
        pages[shown.tabs++] = PAGE_GRAPHICS;
        shown.tab_name[shown.tabs] = tr("Controls");
        pages[shown.tabs++] = PAGE_CONTROLS;
        shown.tab_name[shown.tabs] = "VMU";
        pages[shown.tabs++] = PAGE_VMU;
        chosen = port_downloads;
        found = downloads_look();
        voice_rows = 0;
        for (int i = 0; i < DOWNLOAD_VOICES; i++) {
            if (found->voices >> i & 1) {
                voice_row[voice_rows++] = i;
            }
        }
        if (found->events || voice_rows || found->trouble[0]) {
            shown.tab_name[shown.tabs] = "DLC";
            pages[shown.tabs++] = PAGE_DOWNLOADS;
        }
        if (native_card_path()) {
            shown.tab_name[shown.tabs] = tr("Saves");
            pages[shown.tabs++] = PAGE_SAVES;
        }
    }
    shown.tab = 0;
    shown.cursor = 0;
    lay_out();
    fprintf(stderr, "panel: open (%s)\n", paused ? "pause" : "menu");
}

#if REGION <= REGION_JAPAN
const char saves_file_name[] = "SONICADV_SYS";
#else
const char saves_file_name[] = "SONICADV_INT";
#endif
/* a file of saves is a header with a two-frame icon, then the three saves */
#define SAVES_HEADER (128 + 2 * 512)
#define MINUTE_STEPS 3600
_Static_assert(SAVES_HEADER + SAVE_COUNT * sizeof(struct save) <= SAVES_FILE &&
                   SAVE_COUNT == SAVES_SLOTS, "a file of saves doesn't fit");

int saves_read(const uint8_t *file, struct saves_slot slot[SAVES_SLOTS])
{
    static struct save read[SAVE_COUNT];

    memcpy(read, file + SAVES_HEADER, sizeof read);
    if (!save_check_all(read)) {
        return 0;
    }
    for (int i = 0; i < SAVE_COUNT; i++) {
        slot[i].used = read[i].play_time > 0;
        slot[i].emblems = emblem_count(&read[i]);
        slot[i].minutes = read[i].play_time / MINUTE_STEPS;
    }
    return 1;
}

/* the Saves tab's vsync: 1 where it took the buttons */
static int saves_vsync(uint32_t press)
{
    static const uint32_t buttons[][2] = {
        {PDD_DGT_KU, SAVES_UP}, {PDD_DGT_KD, SAVES_DOWN}, {PDD_DGT_TA, SAVES_USE},
        {PDD_DGT_TY, SAVES_NAME}, {PDD_DGT_TX, SAVES_DELETE}, {PDD_DGT_TB, SAVES_BACK}};
    uint32_t pressed = 0;

    for (size_t i = 0; i < sizeof buttons / sizeof *buttons; i++) {
        pressed |= press & buttons[i][0] ? buttons[i][1] : 0;
    }
    switch (saves_step(pressed)) {
    case SAVES_IDLE:
        return 0;
    case SAVES_BUSY:
        return 1;
    case SAVES_RESTART:
        break;
    }
    close_panel(); /* the other tabs' choices are kept */
    if (sa1_restart) {
        sa1_restart();
    }
    exit(0);
}

/* the working mapping to the game, where it changed, and to the log */
static void keep_controls(void)
{
    if (!memcmp(&mapping, &port_controls, sizeof mapping)) {
        return;
    }
    port_controls = mapping;
    fprintf(stderr, "panel: controls changed:");
    for (int i = 0; i < INPUTS; i++) {
        fprintf(stderr, " %s %s", control_input_key(i), control_button_key(mapping.to[i]));
    }
    fprintf(stderr, " camera %s\n", control_camera_key(mapping.camera));
    if (sa1_controls_changed) {
        sa1_controls_changed(&port_controls);
    }
}

static void keep_hud(void)
{
    if (!memcmp(&hud, &port_hud, sizeof hud)) {
        return;
    }
    port_hud = hud;
    fprintf(stderr, "panel: VMU %s, %s, visible %d, size %d at %d %d, Chao stats %s\n", hud.vmu ? "on" : "off",
            vmu_color_key(hud.color), hud.visible, hud.zoom, hud.x, hud.y, hud.stats ? "on" : "off");
    if (sa1_hud_changed) {
        sa1_hud_changed(&port_hud);
    }
}

static void keep_downloads(void)
{
    if (!found || !memcmp(&chosen, &port_downloads, sizeof chosen)) {
        return;
    }
    port_downloads = chosen;
    downloads_use(&port_downloads);
    if (sa1_downloads_changed) {
        sa1_downloads_changed(&port_downloads);
    }
}

/* Left and Right: the event before or after, with Off ahead of the first, or a voice on and off */
static void downloads_change(int step)
{
    if (shown.cursor) {
        chosen.voices ^= 1U << voice_row[shown.cursor - 1];
        return;
    }
    const int at = (downloads_event_at(found, &chosen) + 1 + found->events + 1 + step) % (found->events + 1);

    memset(chosen.event, 0, sizeof chosen.event);
    strcpy(chosen.event, at ? found->event[at - 1].file : "off");
}

static void place_end(void)
{
    shown.placing = 0;
    if (native_touch) {
        native_touch(0, NULL, NULL);
    }
    lay_out();
}

static void place_begin(void)
{
    before_placing = hud;
    shown.placing = 1;
    touching = 0;
    lay_out();
}

/* a vsync of the placing. a finger on the screen's own picture holds it there, and elsewhere brings its middle. the
 * d-pad moves it too, for a fine touch */
static void place(uint32_t held, uint32_t press)
{
    const struct vmu_place at = vmu_place_of(&hud, native_picture_width);
    int x = at.x + VMU_W * at.zoom / 2, y = at.y + VMU_H * at.zoom / 2, finger_x = 0, finger_y = 0;
    const int touched = native_touch && native_touch(1, &finger_x, &finger_y);
    const int bigger = (press & PDD_DGT_TR ? 1 : 0) - (press & PDD_DGT_TL ? 1 : 0);

    if (press & PDD_DGT_TB) {
        hud = before_placing;
        place_end();
        return;
    }
    if (press & PDD_DGT_TA) {
        place_end();
        return;
    }
    if (touched && !touching) {
        const int on = finger_x >= at.x && finger_x < at.x + VMU_W * at.zoom && finger_y >= at.y &&
                       finger_y < at.y + VMU_H * at.zoom;

        grip_x = on ? x - finger_x : 0;
        grip_y = on ? y - finger_y : 0;
    }
    touching = touched;
    if (touched) {
        x = finger_x + grip_x;
        y = finger_y + grip_y;
    }
    x += 3 * ((held & PDD_DGT_KR ? 1 : 0) - (held & PDD_DGT_KL ? 1 : 0));
    y += 3 * ((held & PDD_DGT_KD ? 1 : 0) - (held & PDD_DGT_KU ? 1 : 0));
    if (touched || bigger || held & (PDD_DGT_KU | PDD_DGT_KD | PDD_DGT_KL | PDD_DGT_KR)) {
        vmu_put(&hud, native_picture_width, x, y, bigger);
    }
}

static void vmu_press(uint32_t press)
{
    const int step = (press & PDD_DGT_KR ? 1 : 0) - (press & PDD_DGT_KL ? 1 : 0);

    switch (shown.cursor) {
    case ROW_VMU:
        hud.vmu ^= step != 0;
        break;
    case ROW_VMU_COLORS:
        hud.color = (int16_t)((hud.color + VMU_COLORS + step) % VMU_COLORS);
        break;
    case ROW_VMU_VISIBLE:
        if (step) {
            vmu_visible_step(&hud, native_picture_width, step);
        }
        break;
    case ROW_VMU_PLACE:
        if (press & PDD_DGT_TA) {
            place_begin();
        }
        break;
    case ROW_STATS:
        hud.stats ^= step != 0;
        break;
    case ROW_VMU_RESET:
        if (press & PDD_DGT_TA) {
            const struct hud_choice before = hud;

            hud_defaults(&hud);
            hud.upright = before.upright; /* the VMU's own, chosen where it is by itself */
            memcpy(hud.skin, before.skin, sizeof hud.skin);
            memcpy(hud.side_skin, before.side_skin, sizeof hud.side_skin);
        }
        break;
    }
}

static void close_panel(void)
{
    int changed = aspect != aspect_at_open;
    int filter_changed = memcmp(&work, &port_filter, sizeof work) != 0;
    const int *tune = work.tune[work.filter];
    char what[96] = "kept";

    state = PANEL_CLOSED;
    if (shown.placing) { /* closed by its host: the place is not confirmed */
        hud = before_placing;
        place_end();
    }
    if (changed) {
        sa1_wide_set(aspect);
        if (sa1_wide_changed) {
            sa1_wide_changed(aspect);
        }
    }
    if (fast != fast_at_open) {
        sa1_fast_set(fast);
        if (sa1_fast_changed) {
            sa1_fast_changed(fast);
        }
        fprintf(stderr, "panel: frame rate %s\n", rates[fast]);
    }
    if (filter_changed) {
        port_filter = work;
        if (sa1_filter_changed) {
            sa1_filter_changed(&port_filter);
        }
        snprintf(what, sizeof what,
                 "changed: scanlines %d mask %d curve %d brightness %d lines %d",
                 tune[TUNE_SCANLINES], tune[TUNE_MASK], tune[TUNE_CURVE],
                 tune[TUNE_BRIGHTNESS], tune[TUNE_LINES]);
    }
    keep_controls();
    keep_hud();
    keep_downloads();
    fprintf(stderr, "panel: closed after %lu vsyncs, aspect %s (%s), filter %s (%s)\n",
            native_vsyncs - opened_at, aspect ? "16:9" : "4:3",
            changed ? "changed" : "kept", filter_key(work.filter), what);
    if (paused) {
        fprintf(stderr, "panel: stage_paused %d\n", stage_paused() ? 1 : 0);
        watch = WATCH_VSYNCS;
        watched = 0;
    }
}

/* a vsync after a close over the game's pause: the L and R presses the
 * game's pad has had, which the panel's tabs ate. the last reports them,
 * with the game's pause and its menu's cursor */
static void watch_game(void)
{
    if (per_info[0]) {
        watched |= per_info[0]->press & (PDD_DGT_TL | PDD_DGT_TR);
    }
    watched |= pad_press_repeat[0] & (PDD_DGT_TL | PDD_DGT_TR);
    if (--watch == 0) {
        fprintf(stderr,
                "panel: %d vsyncs after close: stage_paused %d, pause_choice %d, L/R pressed %d\n",
                WATCH_VSYNCS, stage_paused() ? 1 : 0, (int)pause_choice, watched ? 1 : 0);
    }
}

/* Left/Right on a Graphics row: the filter steps round the list, a
 * percentage by 10 within 0-100, the line count between 240 and 480 */
static void graphics_change(int step)
{
    int row = graphics_row[shown.cursor];
    int *value;

    if (row == ROW_FILTER) {
        work.filter = (work.filter + FILTERS + step) % FILTERS;
        lay_out();
        return;
    }
    if (row == ROW_RESET) {
        return;
    }
    value = &work.tune[work.filter][row];
    if (row == TUNE_LINES) {
        *value = step < 0 ? 240 : 480;
        return;
    }
    *value += 10 * step;
    *value = *value < 0 ? 0 : *value > 100 ? 100 : *value;
}

/* the Controls tab's grid: Left and Right go round a button's inputs, Cross
 * chooses the cell, or the reset. each of the three changes the camera's row */
static void controls_press(uint32_t press)
{
    if (shown.cursor == ROW_CONTROLS_CAMERA) {
        if (press & (PDD_DGT_KL | PDD_DGT_KR | PDD_DGT_TA)) {
            mapping.camera = mapping.camera == CAMERA_D_PAD ? CAMERA_RIGHT_STICK : CAMERA_D_PAD;
        }
        return;
    }
    if (press & PDD_DGT_KL) {
        shown.column = (shown.column + INPUTS - 1) % INPUTS;
    }
    if (press & PDD_DGT_KR) {
        shown.column = (shown.column + 1) % INPUTS;
    }
    if (press & PDD_DGT_TA) {
        if (shown.cursor == ROW_CONTROLS_RESET) {
            controls_defaults(&mapping);
        } else {
            controls_choose(&mapping, shown.column, shown.cursor);
        }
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
    if (watch) {
        watch_game();
    }
    switch (state) {
    case PANEL_CLOSED:
        return press & PAD_PORT_SELECT ? ask_open() : 0;
    case PANEL_PAUSING:
        return pausing();
    case PANEL_OPEN:
        break;
    }
    if (shown.placing) {
        place(held, press);
        return 1;
    }
    if (shown.page == PAGE_SAVES && saves_vsync(press)) {
        return 1;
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
    if (press & PDD_DGT_TR) {
        switch_tab(shown.tab + 1);
    }
    if (press & PDD_DGT_TL) {
        switch_tab(shown.tab - 1);
    }
    if (shown.page == PAGE_DEBUG) {
        if ((press & PDD_DGT_TA) && sa1_debug_do(shown.cursor)) {
            close_panel();
            return 0;
        }
        if (press & (PDD_DGT_KL | PDD_DGT_KR)) {
            sa1_debug_change(shown.cursor);
        }
    } else if (shown.page == PAGE_GRAPHICS) {
        if (press & PDD_DGT_KL) {
            graphics_change(-1);
        }
        if (press & PDD_DGT_KR) {
            graphics_change(1);
        }
        if ((press & PDD_DGT_TA) && graphics_row[shown.cursor] == ROW_RESET) {
            filter_reset(&work, work.filter);
        }
    } else if (shown.page == PAGE_CONTROLS) {
        controls_press(press);
    } else if (shown.page == PAGE_VMU) {
        vmu_press(press);
    } else if (shown.page == PAGE_DOWNLOADS) {
        if (press & (PDD_DGT_KL | PDD_DGT_KR)) {
            downloads_change(press & PDD_DGT_KR ? 1 : -1);
        }
    } else if (shown.page == PAGE_SAVES) {
        return 1; /* saves_vsync had them */
    } else if (shown.cursor == ROW_ASPECT) {
        if (press & PDD_DGT_KL) {
            aspect = (aspect + ASPECTS - 1) % ASPECTS;
        }
        if (press & PDD_DGT_KR) {
            aspect = (aspect + 1) % ASPECTS;
        }
    } else if (shown.cursor == ROW_RATE) {
        if (press & (PDD_DGT_KL | PDD_DGT_KR)) {
            fast = !fast;
        }
    }
    return 1;
}

int sa1_panel_opening(void)
{
    return state == PANEL_PAUSING;
}

void sa1_panel_abort(void)
{
    if (state == PANEL_OPEN) {
        close_panel();
    }
}

/* the Graphics tab's rows as the working choice has them */
static void graphics_view(void)
{
    for (int i = 0; i < shown.rows; i++) {
        int row = graphics_row[i];

        shown.bar[i] = -1;
        if (row == ROW_FILTER) {
            shown.label[i] = tr("Screen filter");
            shown.value[i] = tr(filter_label(work.filter));
        } else if (row == ROW_RESET) {
            shown.label[i] = tr("Reset to default");
            shown.value[i] = NULL;
        } else {
            int value = work.tune[work.filter][row];

            shown.label[i] = tr(filter_tune_label(row));
            snprintf(numbers[i], sizeof numbers[i], row == TUNE_LINES ? "%d" : "%d%%", value);
            shown.value[i] = numbers[i];
            if (row != TUNE_LINES) {
                shown.bar[i] = value;
            }
        }
    }
}

/* the VMU tab's */
static void vmu_view(void)
{
    static const char *const labels[VMU_ROWS] = {TR("VMU screen"), TR("Colors"),     TR("Visibility"),
                                                 TR("Placement"),  TR("Chao stats"), TR("Reset to default")};
    const int visible = vmu_visible_of(&hud, native_picture_width);

    for (int i = 0; i < VMU_ROWS; i++) {
        shown.label[i] = tr(labels[i]);
        shown.value[i] = NULL;
        shown.bar[i] = -1;
    }
    shown.value[ROW_VMU] = tr(hud.vmu ? TR("On") : TR("Off"));
    shown.value[ROW_VMU_COLORS] = tr(vmu_color_label(hud.color));
    snprintf(numbers[ROW_VMU_VISIBLE], sizeof numbers[0], "%d%%", visible);
    shown.value[ROW_VMU_VISIBLE] = numbers[ROW_VMU_VISIBLE];
    shown.bar[ROW_VMU_VISIBLE] = visible;
    shown.value[ROW_STATS] = tr(hud.stats ? TR("On") : TR("Off"));
}

/* the DLC tab's */
static void downloads_view(void)
{
    static const char *const players[] = {"Sonic", "Tails", "Knuckles", "E-102", "Amy", "Big"};
    static char labels[DOWNLOAD_VOICES][64], about[160];
    const int at = downloads_event_at(found, &chosen);
    int all = 1, some = 0;

    for (int i = 0; i < shown.rows; i++) {
        shown.bar[i] = -1;
        shown.fixed[i] = 0;
    }
    shown.label[0] = tr("Event");
    shown.value[0] = at < 0 ? tr("Off") : found->event[at].label;
    shown.fixed[0] = !found->events;
    for (int i = 0; i < voice_rows; i++) {
        snprintf(labels[i], sizeof labels[i], "%s: %s", tr("Menu voice"), tr(download_voice_label(voice_row[i])));
        shown.label[1 + i] = labels[i];
        shown.value[1 + i] = tr(chosen.voices >> voice_row[i] & 1 ? TR("On") : TR("Off"));
    }
    shown.note[0] = shown.note[1] = NULL;
    if (shown.cursor) {
        shown.note[0] = tr("The menus use one of the voices that are on, another each time.");
    } else {
        about[0] = '\0';
        for (int i = 0; at >= 0 && i < 6; i++) {
            if (found->event[at].players >> i & 1) {
                snprintf(about + strlen(about), sizeof about - strlen(about), "%s%s", some++ ? ", " : "", players[i]);
            } else {
                all = 0;
            }
        }
        if (at >= 0 && all) {
            snprintf(about, sizeof about, "%s", tr("For every character."));
        }
        /* the events before the game left Japan have no other texts (download.c's LANGUAGE_FILES) */
        if (at >= 0 && found->event[at].number < 500 && strcmp(words_name(), "ja")) {
            snprintf(about + strlen(about), sizeof about - strlen(about), "%s %s", all ? "" : ".", tr("Its messages are in Japanese."));
        }
        shown.note[0] = about[0] ? about : NULL;
        shown.note[1] = tr("A change starts in the next area or stage.");
    }
    shown.warns = found->trouble[0] != 0;
    if (shown.warns) {
        shown.note[1] = found->trouble;
    }
}

const struct panel_view *sa1_panel_view(void)
{
    if (shown.page == PAGE_DOWNLOADS) {
        downloads_view();
        return &shown;
    }
    if (shown.page == PAGE_VMU) {
        vmu_view();
        return &shown;
    }
    if (shown.page == PAGE_GRAPHICS) {
        graphics_view();
        return &shown;
    }
    if (shown.page == PAGE_SAVES) {
        shown.saves = saves_view();
        shown.hint = shown.saves->hint;
        return &shown;
    }
    if (shown.page == PAGE_DEBUG) {
        for (int i = 0; i < DEBUG_ROWS; i++) {
            shown.bar[i] = -1;
            shown.fixed[i] = i != DEBUG_LOG;
            sa1_debug_row(i, &shown.label[i], &shown.value[i]);
        }
        return &shown;
    }
    if (shown.page == PAGE_CONTROLS) {
        for (int i = 0; i < CONTROLS_ROWS; i++) {
            shown.label[i] = tr(i == ROW_CONTROLS_RESET    ? TR("Reset to default")
                                : i == ROW_CONTROLS_CAMERA ? TR("Camera")
                                                           : control_button_use(i));
            shown.value[i] = i == ROW_CONTROLS_CAMERA ? tr(control_camera_use(mapping.camera)) : NULL;
            shown.bar[i] = -1;
        }
        return &shown;
    }
    shown.label[ROW_ASPECT] = tr("Aspect ratio");
    shown.value[ROW_ASPECT] = tr(aspects[aspect]);
    shown.label[ROW_RATE] = tr("Frame rate");
    shown.value[ROW_RATE] = tr(rates[fast]);
    for (int i = 0; i < DISPLAY_ROWS; i++) {
        shown.bar[i] = -1;
        shown.fixed[i] = 0;
    }
    return &shown;
}
