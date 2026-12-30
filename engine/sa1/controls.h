/* the Vita's buttons and right stick to the Dreamcast's buttons, as the
 * settings panel's Controls tab sets them. an input gives one button or
 * none, a button may have several inputs, and none is ever left without one.
 * Start, Select and the left stick are not here: they are fixed. the camera is
 * the right stick's or the d-pad's. the right stick leaves the d-pad to walk,
 * and the d-pad leaves walking to the left stick */
#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdint.h>

enum control_input {
    INPUT_CROSS, INPUT_CIRCLE, INPUT_SQUARE, INPUT_TRIANGLE, INPUT_L, INPUT_R,
    INPUT_STICK_LEFT, INPUT_STICK_RIGHT, INPUT_STICK_UP, INPUT_STICK_DOWN, INPUTS
};

enum control_button { CONTROL_A, CONTROL_B, CONTROL_X, CONTROL_Y, CONTROL_L, CONTROL_R, CONTROLS, CONTROL_NONE = -1 };

enum control_camera { CAMERA_RIGHT_STICK, CAMERA_D_PAD, CAMERAS };

struct controls {
    signed char to[INPUTS]; /* an enum control_button */
    signed char camera; /* an enum control_camera */
};

/* the four sides of what moves the camera, for a look round, and which of L
 * and R its left and right are, for a turn. a player may have those two the
 * other way about in the tab, and a look to the left is still one */
enum {
    CAMERA_LEFT = 1, CAMERA_RIGHT = 2, CAMERA_UP = 4, CAMERA_DOWN = 8,
    CAMERA_TURN_LEFT = 16, CAMERA_TURN_RIGHT = 32
};
/* the sides held, for camera_pad.c, or -1 where no live pad tells them and
 * the camera takes the pad as it is */
extern int port_camera_sides;

/* the choice in use */
extern struct controls port_controls;
/* the panel closed on another choice, now in port_controls: a host saves it */
extern void (*sa1_controls_changed)(const struct controls *c);

void controls_defaults(struct controls *c);
/* 1 where every button has an input */
int controls_whole(const struct controls *c);
/* the grid's Cross: the input gives the button, or no longer does where it
 * did. a button that would lose its last input keeps it, or trades it for one
 * of the other's */
void controls_choose(struct controls *c, int input, int button);
/* a word of inputs, bit n the enum's n, to one of buttons, likewise */
uint32_t controls_map(const struct controls *c, uint32_t inputs);
/* the right stick's inputs for its place, -128 to 127, from those it held */
uint32_t controls_stick(uint32_t held, int x, int y);
/* those of inputs that are the right stick's sides and move the camera: not
 * the ones given to a button other than L or R */
uint32_t controls_camera_inputs(const struct controls *c, uint32_t inputs);
/* the camera's sides and turn for sides held, CAMERA_LEFT to CAMERA_DOWN. a
 * turn goes by what the tab gives the right stick's left and right */
int controls_camera_turn(const struct controls *c, int sides);
/* whether an input does nothing now: the right stick's, as the d-pad has the
 * camera */
int controls_idle(const struct controls *c, int input);

/* the settings file's names, and what a button does, for the tab */
const char *control_input_key(int input);
const char *control_button_key(int button); /* "none" for CONTROL_NONE */
const char *control_button_use(int button);
const char *control_camera_key(int camera);
const char *control_camera_use(int camera);

#endif
