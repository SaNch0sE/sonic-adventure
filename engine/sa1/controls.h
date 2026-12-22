/* the Vita's buttons and right stick to the Dreamcast's buttons, as the
 * settings panel's Controls tab sets them. an input gives one button or
 * none, a button may have several inputs, and none is ever left without one.
 * Start, Select, the d-pad and the left stick are not here: they are fixed */
#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdint.h>

enum control_input {
    INPUT_CROSS, INPUT_CIRCLE, INPUT_SQUARE, INPUT_TRIANGLE, INPUT_L, INPUT_R,
    INPUT_STICK_LEFT, INPUT_STICK_RIGHT, INPUT_STICK_UP, INPUT_STICK_DOWN, INPUTS
};

enum control_button { CONTROL_A, CONTROL_B, CONTROL_X, CONTROL_Y, CONTROL_L, CONTROL_R, CONTROLS, CONTROL_NONE = -1 };

struct controls {
    signed char to[INPUTS]; /* an enum control_button */
};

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

/* the settings file's names, and what a button does, for the tab */
const char *control_input_key(int input);
const char *control_button_key(int button); /* "none" for CONTROL_NONE */
const char *control_button_use(int button);

#endif
