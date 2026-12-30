/* the Controls tab's mapping (controls.h) */
#include "controls.h"
#include "words.h"

#include <stddef.h>

/* the right stick presses a side past PRESS of its 127, and lets it go
 * within RELEASE */
#define PRESS 64
#define RELEASE 48

struct controls port_controls = {{CONTROL_A, CONTROL_B, CONTROL_X, CONTROL_Y, CONTROL_L, CONTROL_R,
                                  CONTROL_L, CONTROL_R, CONTROL_NONE, CONTROL_NONE}, CAMERA_RIGHT_STICK};
int port_camera_sides = -1;
void (*sa1_controls_changed)(const struct controls *c);

void controls_defaults(struct controls *c)
{
    *c = (struct controls){{CONTROL_A, CONTROL_B, CONTROL_X, CONTROL_Y, CONTROL_L, CONTROL_R,
                            CONTROL_L, CONTROL_R, CONTROL_NONE, CONTROL_NONE}, CAMERA_RIGHT_STICK};
}

/* the first input but one that gives a button, or -1 */
static int input_of(const struct controls *c, int button, int but)
{
    for (int i = 0; i < INPUTS; i++) {
        if (i != but && c->to[i] == button) {
            return i;
        }
    }
    return -1;
}

int controls_whole(const struct controls *c)
{
    for (int b = 0; b < CONTROLS; b++) {
        if (input_of(c, b, -1) < 0) {
            return 0;
        }
    }
    return 1;
}

void controls_choose(struct controls *c, int input, int button)
{
    const int old = c->to[input], other = input_of(c, button, input);

    if (old == button) {
        if (other >= 0) {
            c->to[input] = CONTROL_NONE;
        }
        return;
    }
    c->to[input] = (signed char)button;
    if (old != CONTROL_NONE && other >= 0 && input_of(c, old, -1) < 0) {
        c->to[other] = (signed char)old;
    }
}

uint32_t controls_map(const struct controls *c, uint32_t inputs)
{
    uint32_t held = 0;

    for (int i = 0; i < INPUTS; i++) {
        if ((inputs >> i & 1) && c->to[i] != CONTROL_NONE) {
            held |= 1U << c->to[i];
        }
    }
    return held;
}

uint32_t controls_stick(uint32_t held, int x, int y)
{
    const int push[] = {-x, x, -y, y};
    uint32_t now = 0;

    for (int side = 0; side < 4; side++) {
        const uint32_t bit = 1U << (INPUT_STICK_LEFT + side);

        now |= push[side] >= (held & bit ? RELEASE : PRESS) ? bit : 0;
    }
    return now;
}

uint32_t controls_camera_inputs(const struct controls *c, uint32_t inputs)
{
    uint32_t sides = 0;

    for (int i = INPUT_STICK_LEFT; i <= INPUT_STICK_DOWN; i++) {
        if (c->to[i] == CONTROL_NONE || c->to[i] == CONTROL_L || c->to[i] == CONTROL_R) {
            sides |= 1U << i;
        }
    }
    return inputs & sides;
}

int controls_camera_sides(const struct controls *c, uint32_t inputs)
{
    const uint32_t held = controls_camera_inputs(c, inputs);
    int sides = 0;

    for (int side = 0; side < 4; side++) {
        const int input = INPUT_STICK_LEFT + side;

        if (held >> input & 1) {
            sides |= c->to[input] == CONTROL_L   ? CAMERA_LEFT
                     : c->to[input] == CONTROL_R ? CAMERA_RIGHT
                                                 : CAMERA_LEFT << side;
        }
    }
    return sides;
}

int controls_idle(const struct controls *c, int input)
{
    return c->camera == CAMERA_D_PAD && controls_camera_inputs(c, 1U << input) != 0;
}

const char *control_camera_key(int camera)
{
    return camera == CAMERA_D_PAD ? "d_pad" : "right_stick";
}

const char *control_camera_use(int camera)
{
    return camera == CAMERA_D_PAD ? TR("D-pad, right stick off") : TR("Right stick, D-pad walks");
}

const char *control_input_key(int input)
{
    static const char *const keys[INPUTS] = {"cross", "circle", "square", "triangle", "l", "r",
                                             "right_stick_left", "right_stick_right", "right_stick_up",
                                             "right_stick_down"};

    return keys[input];
}

const char *control_button_key(int button)
{
    static const char *const keys[CONTROLS] = {"A", "B", "X", "Y", "L", "R"};

    return button == CONTROL_NONE ? "none" : keys[button];
}

const char *control_button_use(int button)
{
    /* pad.c's pad_jump_buttons, pad_action_buttons and pad_grab_buttons,
     * and camera_step_manual's */
    static const char *const uses[CONTROLS] = {TR("Jump"), TR("Action"), TR("Action"), TR("Grab, zoom"),
                                               TR("Camera left"), TR("Camera right")};

    return uses[button];
}
