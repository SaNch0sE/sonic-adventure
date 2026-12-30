/* the controls' mapping (engine/sa1/controls.h): what each input gives, the
 * grid's choices, and that no button is ever left without an input */
#include "controls.h"

#include <stdio.h>

static int failures;

#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("FAIL %s: %s (line %d)\n", __func__, #c, __LINE__); \
            failures++; \
        } \
    } while (0)

#define IN(i) (1U << (i))

static void defaults_are_the_pads_own(void)
{
    struct controls c;

    controls_defaults(&c);
    CHECK(controls_map(&c, IN(INPUT_CROSS)) == IN(CONTROL_A));
    CHECK(controls_map(&c, IN(INPUT_CIRCLE)) == IN(CONTROL_B));
    CHECK(controls_map(&c, IN(INPUT_SQUARE)) == IN(CONTROL_X));
    CHECK(controls_map(&c, IN(INPUT_TRIANGLE)) == IN(CONTROL_Y));
    CHECK(controls_map(&c, IN(INPUT_L) | IN(INPUT_R)) == (IN(CONTROL_L) | IN(CONTROL_R)));
    CHECK(controls_map(&c, IN(INPUT_STICK_LEFT)) == IN(CONTROL_L));
    CHECK(controls_map(&c, IN(INPUT_STICK_RIGHT)) == IN(CONTROL_R));
    CHECK(controls_map(&c, IN(INPUT_STICK_UP) | IN(INPUT_STICK_DOWN)) == 0);
}

static void a_free_input_is_added(void)
{
    struct controls c;

    controls_defaults(&c);
    controls_choose(&c, INPUT_STICK_UP, CONTROL_A);
    CHECK(c.to[INPUT_STICK_UP] == CONTROL_A && c.to[INPUT_CROSS] == CONTROL_A);
}

static void a_last_input_trades(void)
{
    struct controls c;

    controls_defaults(&c);
    controls_choose(&c, INPUT_CIRCLE, CONTROL_A);
    CHECK(c.to[INPUT_CIRCLE] == CONTROL_A && c.to[INPUT_CROSS] == CONTROL_B);
}

static void a_chosen_input_is_taken_away_but_not_the_last(void)
{
    struct controls c;

    controls_defaults(&c);
    controls_choose(&c, INPUT_STICK_LEFT, CONTROL_L);
    CHECK(c.to[INPUT_STICK_LEFT] == CONTROL_NONE);
    controls_choose(&c, INPUT_L, CONTROL_L);
    CHECK(c.to[INPUT_L] == CONTROL_L);
}

static void no_choices_ever_strand_a_button(void)
{
    struct controls c;
    unsigned seed = 1;

    controls_defaults(&c);
    for (int n = 0; n < 100000; n++) {
        int input, button;

        seed = seed * 1103515245U + 12345U;
        input = (int)((seed >> 16) % INPUTS);
        seed = seed * 1103515245U + 12345U;
        button = (int)((seed >> 16) % CONTROLS);
        controls_choose(&c, input, button);
        if (!controls_whole(&c)) {
            CHECK(!"a button has no input");
            return;
        }
    }
}

static void a_stick_presses_past_half_and_lets_go_later(void)
{
    uint32_t held = controls_stick(0, -60, 0);

    CHECK(held == 0);
    held = controls_stick(held, -70, 10);
    CHECK(held == IN(INPUT_STICK_LEFT));
    held = controls_stick(held, -55, 0);
    CHECK(held == IN(INPUT_STICK_LEFT));
    held = controls_stick(held, -40, 0);
    CHECK(held == 0);
    CHECK(controls_stick(0, 127, 0) == IN(INPUT_STICK_RIGHT));
    CHECK(controls_stick(0, 0, -127) == IN(INPUT_STICK_UP));
    CHECK(controls_stick(0, 0, 127) == IN(INPUT_STICK_DOWN));
    CHECK(controls_stick(IN(INPUT_STICK_LEFT), 127, 0) == IN(INPUT_STICK_RIGHT));
}

static void the_right_sticks_sides_move_the_camera(void)
{
    struct controls c;

    controls_defaults(&c);
    CHECK(controls_camera_inputs(&c, IN(INPUT_L) | IN(INPUT_STICK_UP)) == IN(INPUT_STICK_UP));
    CHECK(controls_camera_turn(&c, CAMERA_LEFT | CAMERA_UP) == (CAMERA_LEFT | CAMERA_UP | CAMERA_TURN_LEFT));
    CHECK(controls_camera_turn(&c, CAMERA_RIGHT) == (CAMERA_RIGHT | CAMERA_TURN_RIGHT));
    /* turned about in the tab: it turns the other way alone, and still looks its own way */
    controls_choose(&c, INPUT_STICK_LEFT, CONTROL_R);
    controls_choose(&c, INPUT_STICK_RIGHT, CONTROL_L);
    CHECK(controls_camera_turn(&c, CAMERA_LEFT) == (CAMERA_LEFT | CAMERA_TURN_RIGHT));
    CHECK(controls_camera_turn(&c, CAMERA_RIGHT) == (CAMERA_RIGHT | CAMERA_TURN_LEFT));
    controls_choose(&c, INPUT_STICK_UP, CONTROL_X);
    CHECK(controls_camera_inputs(&c, IN(INPUT_STICK_UP)) == 0);
    CHECK(!controls_idle(&c, INPUT_STICK_LEFT));
    c.camera = CAMERA_D_PAD;
    CHECK(controls_idle(&c, INPUT_STICK_LEFT) && !controls_idle(&c, INPUT_STICK_UP) && !controls_idle(&c, INPUT_L));
}

int main(void)
{
    the_right_sticks_sides_move_the_camera();
    defaults_are_the_pads_own();
    a_free_input_is_added();
    a_last_input_trades();
    a_chosen_input_is_taken_away_but_not_the_last();
    no_choices_ever_strand_a_button();
    a_stick_presses_past_half_and_lets_go_later();
    printf("controls: %d failures\n", failures);
    return failures != 0;
}
