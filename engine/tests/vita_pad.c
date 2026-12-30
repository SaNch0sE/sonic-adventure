/* the Vita's pad (engine/vita/pad.c) over samples of this test's own: the
 * mapping, the right stick, taps, and the panel's unmapped word. the few
 * names of psp2/ctrl.h that it reads are here */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    SCE_CTRL_SELECT = 1, SCE_CTRL_START = 8, SCE_CTRL_UP = 0x10, SCE_CTRL_RIGHT = 0x20, SCE_CTRL_DOWN = 0x40,
    SCE_CTRL_LEFT = 0x80, SCE_CTRL_LTRIGGER = 0x100, SCE_CTRL_RTRIGGER = 0x200, SCE_CTRL_TRIANGLE = 0x1000,
    SCE_CTRL_CIRCLE = 0x2000, SCE_CTRL_CROSS = 0x4000, SCE_CTRL_SQUARE = 0x8000, SCE_CTRL_INTERCEPTED = 0x10000,
};
#define SCE_CTRL_MODE_ANALOG_WIDE 2
typedef struct {
    uint64_t timeStamp;
    uint32_t buttons;
    uint8_t lx, ly, rx, ry;
} SceCtrlData;

static SceCtrlData queue[16];
static int queued;
static uint64_t now;

static int sceCtrlPeekBufferPositive(int port, SceCtrlData *data, int count)
{
    (void)port, (void)count;
    memcpy(data, queue, sizeof queue);
    return queued;
}
static int sceCtrlSetSamplingMode(int mode) { return mode; }

#include "../vita/pad.c"

uint32_t (*native_pad_unmapped)(void);
void (*native_pad_read)(void *pad);

static struct native_pad pad;
static int failures;

#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("FAIL %s: %s (line %d)\n", __func__, #c, __LINE__); \
            failures++; \
        } \
    } while (0)

static void sample(uint32_t buttons, int rx, int ry)
{
    queue[queued++] = (SceCtrlData){++now, buttons, 128, 128, (uint8_t)rx, (uint8_t)ry};
}

static void scan(void)
{
    native_pad_read(&pad);
    queued = 0;
}

/* a scan of one sample, the stick at rest */
static void hold(uint32_t buttons)
{
    sample(buttons, 128, 128);
    scan();
}

static void the_right_stick_turns_the_camera(void)
{
    sample(0, 0, 128);
    scan();
    CHECK(pad.on == DC_L && pad.press == DC_L && pad.l == 255);
    CHECK(native_pad_unmapped() == 0);
    sample(0, 255, 128);
    scan();
    CHECK(pad.on == DC_R && pad.release == DC_L);
    hold(0);
    CHECK(pad.on == 0);
}

static void l_and_r_are_the_triggers(void)
{
    hold(SCE_CTRL_LTRIGGER);
    CHECK(pad.on == DC_L && pad.press == DC_L && pad.l == 255 && native_pad_unmapped() == DC_L);
    hold(SCE_CTRL_RTRIGGER);
    CHECK(pad.on == DC_R && pad.r == 255 && pad.l == 0 && native_pad_unmapped() == DC_R);
    hold(0);
}

static void a_mapped_button_leaves_the_panels_alone(void)
{
    controls_choose(&port_controls, INPUT_CIRCLE, CONTROL_A);
    hold(SCE_CTRL_CIRCLE | SCE_CTRL_START | SCE_CTRL_SELECT);
    CHECK(pad.on == (DC_A | DC_START | PAD_PORT_SELECT));
    CHECK(native_pad_unmapped() == (DC_B | DC_START | PAD_PORT_SELECT));
    hold(0);
    controls_defaults(&port_controls);
    hold(0);
}

static void a_button_held_at_the_change_waits_for_its_release(void)
{
    hold(SCE_CTRL_CIRCLE);
    CHECK(pad.on == DC_B);
    controls_choose(&port_controls, INPUT_CIRCLE, CONTROL_A);
    hold(SCE_CTRL_CIRCLE);
    CHECK(pad.on == 0 && pad.press == 0);
    hold(SCE_CTRL_CIRCLE | SCE_CTRL_CROSS);
    CHECK(pad.on == DC_B);
    hold(0);
    hold(SCE_CTRL_CIRCLE);
    CHECK(pad.on == DC_A && pad.press == DC_A);
    hold(0);
    controls_defaults(&port_controls);
    hold(0);
}

static void a_tap_between_scans_is_held_for_one(void)
{
    sample(SCE_CTRL_CROSS, 128, 128);
    sample(0, 128, 128);
    scan();
    CHECK(pad.press == DC_A && native_pad_unmapped() == DC_A);
    hold(0);
    CHECK(pad.on == 0 && native_pad_unmapped() == 0);
}

static void the_camera_is_the_sticks_and_the_d_pad_walks(void)
{
    sample(SCE_CTRL_UP, 128, 0);
    scan();
    CHECK(pad.y1 == -128 && pad.on == DC_UP && port_camera_sides == CAMERA_UP);
    sample(0, 0, 128);
    scan();
    CHECK(pad.on == DC_L && port_camera_sides == (CAMERA_LEFT | CAMERA_TURN_LEFT));
    /* a player's own settings: L and R, and the stick's sides, the other way about */
    port_controls.to[INPUT_L] = port_controls.to[INPUT_STICK_LEFT] = CONTROL_R;
    port_controls.to[INPUT_R] = port_controls.to[INPUT_STICK_RIGHT] = CONTROL_L;
    hold(0);
    sample(0, 0, 128);
    scan();
    CHECK(pad.on == DC_R && port_camera_sides == (CAMERA_LEFT | CAMERA_TURN_RIGHT));
    controls_defaults(&port_controls);
    hold(0);
    hold(SCE_CTRL_LEFT);
    CHECK(pad.x1 == -128 && port_camera_sides == 0);
    /* a side given to a button is no longer the camera's */
    controls_choose(&port_controls, INPUT_STICK_UP, CONTROL_A);
    hold(0);
    sample(0, 128, 0);
    scan();
    CHECK(pad.on == DC_A && port_camera_sides == 0);
    controls_defaults(&port_controls);
    hold(0);
}

static void the_d_pad_takes_the_camera_and_stops_walking(void)
{
    port_controls.camera = CAMERA_D_PAD;
    hold(0);
    hold(SCE_CTRL_UP | SCE_CTRL_LEFT);
    CHECK(pad.x1 == 0 && pad.y1 == 0 && port_camera_sides == (CAMERA_UP | CAMERA_LEFT | CAMERA_TURN_LEFT));
    /* the menus still have it */
    CHECK(pad.on == (DC_UP | DC_LEFT) && native_pad_unmapped() == (DC_UP | DC_LEFT));
    /* the right stick's camera sides do nothing, a button's side does */
    controls_choose(&port_controls, INPUT_STICK_UP, CONTROL_A);
    hold(0);
    sample(0, 0, 128);
    scan();
    CHECK(pad.on == 0 && port_camera_sides == 0);
    sample(0, 128, 0);
    scan();
    CHECK(pad.on == DC_A);
    /* L and R turn it as ever, and the left stick walks */
    hold(SCE_CTRL_LTRIGGER);
    CHECK(pad.on == DC_L);
    queue[queued++] = (SceCtrlData){++now, 0, 0, 128, 128, 128};
    scan();
    CHECK(pad.x1 < -100);
    controls_defaults(&port_controls);
    hold(0);
}

int main(void)
{
    vita_pad_open();
    hold(0);
    the_camera_is_the_sticks_and_the_d_pad_walks();
    the_d_pad_takes_the_camera_and_stops_walking();
    the_right_stick_turns_the_camera();
    l_and_r_are_the_triggers();
    a_mapped_button_leaves_the_panels_alone();
    a_button_held_at_the_change_waits_for_its_release();
    a_tap_between_scans_is_held_for_one();
    printf("vita_pad: %d failures\n", failures);
    return failures != 0;
}
