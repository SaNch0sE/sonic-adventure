/* the Vita's buttons and sticks as the Dreamcast's first pad, read at each of
 * the game's scans (engine/native/pads.c). the face buttons, L, R and the
 * right stick's four sides give what the settings' Controls tab says
 * (../sa1/controls.h). Start, Select and the d-pad are fixed. the d-pad also
 * pushes the stick to its end, as play's input.cpp does, unless it has the
 * camera. the sides of what has it go to camera_pad.c. a button pressed and
 * let go between two scans is held for one scan, so a short tap still reaches
 * the game */
#include <math.h>
#include <psp2/ctrl.h>
#include <stdint.h>
#include <string.h>

#include "../sa1/controls.h"
#include "native.h"
#include "pad.h"

/* Shinobi's PDD_DGT bits (sdk/include/shinobi.h) */
enum {
    DC_C = 1 << 0, DC_B = 1 << 1, DC_A = 1 << 2, DC_START = 1 << 3,
    DC_UP = 1 << 4, DC_DOWN = 1 << 5, DC_LEFT = 1 << 6, DC_RIGHT = 1 << 7,
    DC_Z = 1 << 8, DC_Y = 1 << 9, DC_X = 1 << 10, DC_R = 1 << 16, DC_L = 1 << 17,
};

static const struct {
    uint32_t vita, dc;
} buttons[] = {
    {SCE_CTRL_CROSS, DC_A},    {SCE_CTRL_CIRCLE, DC_B}, {SCE_CTRL_SQUARE, DC_X},
    {SCE_CTRL_TRIANGLE, DC_Y}, {SCE_CTRL_START, DC_START}, {SCE_CTRL_UP, DC_UP},
    {SCE_CTRL_DOWN, DC_DOWN},  {SCE_CTRL_LEFT, DC_LEFT}, {SCE_CTRL_RIGHT, DC_RIGHT},
    {SCE_CTRL_LTRIGGER, DC_L}, {SCE_CTRL_RTRIGGER, DC_R},
    /* the port's own, which pads.c keeps from the game */
    {SCE_CTRL_SELECT, PAD_PORT_SELECT},
};

/* the inputs' own buttons and the pad's, in the order of controls.h's enums */
static const uint32_t input_buttons[] = {SCE_CTRL_CROSS,    SCE_CTRL_CIRCLE,   SCE_CTRL_SQUARE,
                                         SCE_CTRL_TRIANGLE, SCE_CTRL_LTRIGGER, SCE_CTRL_RTRIGGER};
static const uint32_t control_bits[CONTROLS] = {DC_A, DC_B, DC_X, DC_Y, DC_L, DC_R};
#define MAPPED (DC_A | DC_B | DC_X | DC_Y | DC_L | DC_R)

/* a worn stick rests this far from its centre, and reaches its end here */
#define REST 22.0f
#define END 120.0f

static uint32_t dc_buttons(uint32_t vita)
{
    uint32_t held = 0;

    if (vita & SCE_CTRL_INTERCEPTED) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; i++) {
        held |= vita & buttons[i].vita ? buttons[i].dc : 0;
    }
    return held;
}

/* the inputs a sample's buttons hold, without the stick's */
static uint32_t inputs_held(uint32_t vita)
{
    uint32_t held = 0;

    if (vita & SCE_CTRL_INTERCEPTED) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof input_buttons / sizeof input_buttons[0]; i++) {
        held |= vita & input_buttons[i] ? 1U << i : 0;
    }
    return held;
}

static uint32_t mapped(uint32_t inputs)
{
    const uint32_t given = controls_map(&port_controls, inputs);
    uint32_t held = 0;

    for (int b = 0; b < CONTROLS; b++) {
        held |= given >> b & 1 ? control_bits[b] : 0;
    }
    return held;
}

/* a stick of 0 to 255 as the pad's -128 to 127, nothing inside its rest */
static void stick(uint8_t vx, uint8_t vy, int16_t *x, int16_t *y)
{
    float fx = (float)vx - 128.0f, fy = (float)vy - 128.0f;
    float m = sqrtf(fx * fx + fy * fy);

    *x = *y = 0;
    if (m <= REST) {
        return;
    }
    float k = (m >= END ? 127.0f : 127.0f * (m - REST) / (END - REST)) / m;

    *x = (int16_t)lrintf(fx * k);
    *y = (int16_t)lrintf(fy * k);
}

/* the camera's sides, from the right stick's inputs or the d-pad's bits */
static int camera_sides(uint32_t inputs, uint32_t held)
{
    int sides = (int)(controls_camera_inputs(&port_controls, inputs) >> INPUT_STICK_LEFT);

    if (port_controls.camera == CAMERA_D_PAD) {
        sides = (held & DC_LEFT ? CAMERA_LEFT : 0) | (held & DC_RIGHT ? CAMERA_RIGHT : 0) |
                (held & DC_UP ? CAMERA_UP : 0) | (held & DC_DOWN ? CAMERA_DOWN : 0);
    }
    return controls_camera_turn(&port_controls, sides);
}

static uint64_t last_seen;
static uint32_t last_held;
/* the pad unmapped, for the settings panel; the inputs held, and those that
 * count for nothing until they are let go: they were held as the mapping
 * changed, and would press their new buttons */
static uint32_t plain, last_inputs, muted;
static struct controls mapped_by;
static int16_t sticks[4];

static void read_pad(void *record)
{
    struct native_pad *pad = record;
    SceCtrlData data[16];
    int n = sceCtrlPeekBufferPositive(0, data, 16);
    uint32_t between = 0, plain_between = 0, inputs = last_inputs, held, plain_now = plain;
    const SceCtrlData *newest = NULL;

    if (memcmp(&mapped_by, &port_controls, sizeof mapped_by)) {
        mapped_by = port_controls;
        muted = last_inputs;
    }
    for (int i = 0; i < n; i++) {
        if (data[i].timeStamp <= last_seen) {
            continue;
        }
        plain_between |= dc_buttons(data[i].buttons);
        between |= (dc_buttons(data[i].buttons) & ~MAPPED) | mapped(inputs_held(data[i].buttons) & ~muted);
        if (!newest || data[i].timeStamp > newest->timeStamp) {
            newest = &data[i];
        }
    }
    if (!newest) {
        held = last_held;
        between = plain_between = 0;
    } else {
        last_seen = newest->timeStamp;
        plain_now = dc_buttons(newest->buttons);
        stick(newest->lx, newest->ly, &sticks[0], &sticks[1]);
        stick(newest->rx, newest->ry, &sticks[2], &sticks[3]);
        if (newest->buttons & SCE_CTRL_INTERCEPTED) {
            sticks[0] = sticks[1] = sticks[2] = sticks[3] = 0;
        }
        inputs = inputs_held(newest->buttons) | controls_stick(last_inputs, sticks[2], sticks[3]);
        muted &= inputs;
        held = inputs & ~muted;
        if (port_controls.camera == CAMERA_D_PAD) {
            held &= ~controls_camera_inputs(&port_controls, held);
        }
        held = (plain_now & ~MAPPED) | mapped(held);
    }
    pad->x1 = sticks[0];
    pad->y1 = sticks[1];
    pad->x2 = sticks[2];
    pad->y2 = sticks[3];
    /* a tap that came and went since the last scan */
    held |= between & ~last_held;
    plain = plain_now | (plain_between & ~plain);
    last_inputs = inputs;
    port_camera_sides = camera_sides(inputs & ~muted, held);
    if (port_controls.camera != CAMERA_D_PAD) {
        if (held & (DC_LEFT | DC_RIGHT)) {
            pad->x1 = held & DC_LEFT ? -128 : 127;
        }
        if (held & (DC_UP | DC_DOWN)) {
            pad->y1 = held & DC_UP ? -128 : 127;
        }
    }
    pad->l = held & DC_L ? 255 : 0;
    pad->r = held & DC_R ? 255 : 0;
    pad->on = held;
    pad->off = ~held;
    pad->press = held & ~last_held;
    pad->release = last_held & ~held;
    last_held = held;
}

static uint32_t unmapped(void)
{
    return plain;
}

void vita_pad_open(void)
{
    mapped_by = port_controls;
    native_pad_unmapped = unmapped;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    native_pad_read = read_pad;
}
