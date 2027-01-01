/* the port's skip of the staff roll, which SEGA's runs to its end. Start
 * shows a prompt. Start again, while the prompt shows, darkens the screen,
 * and the roll goes on from where its last picture ends. staff_roll.c draws
 * both. engine/tests/roll_skip.c holds this to its times */
#ifndef SUMMARY_ROLL_SKIP_H
#define SUMMARY_ROLL_SKIP_H
#ifdef NONMATCHING
#include <sg_xpt.h>

/* in the roll's steps, 60 a second. the prompt shows for ROLL_SKIP_SHOWN,
 * the last ROLL_SKIP_FADE of them fading out, as it fades in. a press within
 * ROLL_SKIP_GUARD of the one that showed it does nothing, so that a double
 * tap skips nothing. the screen darkens over ROLL_SKIP_DARKEN */
#define ROLL_SKIP_SHOWN 240
#define ROLL_SKIP_GUARD 30
#define ROLL_SKIP_FADE 15
#define ROLL_SKIP_DARKEN 30

/* all 0 as the roll starts */
struct roll_skip {
    int shown; /* the prompt's steps so far, or 0 while it doesn't show */
    int dark; /* the steps the screen has darkened */
};

/* one step. pressed is TRUE where Start went down on it. it returns TRUE on
 * the step the screen is black, where the roll is to go on */
static inline Bool roll_skip_step(struct roll_skip *skip, Bool pressed)
{
    if (skip->dark > 0) {
        return ++skip->dark == ROLL_SKIP_DARKEN;
    }
    if (skip->shown == 0) {
        skip->shown = pressed ? 1 : 0;
    } else if (pressed && skip->shown > ROLL_SKIP_GUARD) {
        skip->dark = 1;
    } else if (++skip->shown > ROLL_SKIP_SHOWN) {
        skip->shown = 0;
    }
    return FALSE;
}

/* how much of the prompt shows, and of the black, from 0 to 1 */
static inline Float roll_skip_prompt(const struct roll_skip *skip)
{
    int left = ROLL_SKIP_SHOWN + 1 - skip->shown;
    int steps = skip->shown < left ? skip->shown : left;

    return steps < ROLL_SKIP_FADE ? (Float)steps / ROLL_SKIP_FADE : 1.0F;
}

static inline Float roll_skip_cover(const struct roll_skip *skip)
{
    return skip->dark < ROLL_SKIP_DARKEN ? (Float)skip->dark / ROLL_SKIP_DARKEN
                                         : 1.0F;
}
#endif
#endif
