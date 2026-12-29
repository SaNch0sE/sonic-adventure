/* Knuckles' full charge let go by a jump, src/player/knuckles.c on a host
 * with a game of the test's own. the jump curls him up a step before
 * knuckles_charge_heat starts his homing, and his fall after a homing
 * doesn't uncurl him. the test checks that he homes uncurled, and that a
 * charge let go too soon leaves the jump as it is, curled up.
 * engine-test runs this, and tests/test_knuckles_heat.py builds it again for
 * make test. it includes knuckles.c whole and links by --gc-sections, which
 * drops the functions the test doesn't call, and the game they need. it
 * returns 0, or prints the line of the first check that fails and returns
 * 1 */
#include <stdio.h>

/* main.h declares the game's main, which returns nothing. the game's source
 * is held to its own warnings, not to the test's */
#define main game_main
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "player/knuckles.c"
#pragma clang diagnostic pop
#undef main

PDS_PERIPHERAL pad_records[8];
Uint32 pad_action_buttons = PDD_DGT_TX;

Uint16 stage_get_stage_act(void)
{
    return STAGE_ACT(STAGE_CHAOS0, 0);
}
void camera_override_mode(Sint16 mode, Uint8 adjust)
{
    (void)mode, (void)adjust;
}
int sound_play(int se, int id, int priority, int volume)
{
    (void)se, (void)id, (void)priority, (void)volume;
    return 0;
}
int sound_play_held(int se, int id, int priority, int volume)
{
    (void)se, (void)id, (void)priority, (void)volume;
    return 0;
}
void sound_stop_id(int id)
{
    (void)id;
}
void knuckles_pulse_in(void)
{
}
void knuckles_pulse_out(void)
{
}
void knuckles_trail_clear(void)
{
}

#define CHECK(c)                                                               \
    do {                                                                       \
        if (!(c)) {                                                            \
            printf("knuckles_heat: line %d: %s\n", __LINE__, #c);              \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static struct task_work work;
static struct player record;

/* the step after his jump from the ground, with charge of his heat */
static void jump(int charge)
{
    work.mode = KNUCKLES_JUMP;
    work.flags = PLAYER_ATTACKING;
    record.upgrades = PLAYER_KNUCKLES_FIGHTING_GLOVES;
    CHARGE(&record) = (Sint16)charge;
    pad_records[0].on = PDD_DGT_TX;
    knuckles_charge_heat(&work, &record);
}

int main(void)
{
    jump(KNUCKLES_CHARGED);
    CHECK(work.mode == KNUCKLES_HOMING);
    CHECK(CHARGE(&record) == -1);
    CHECK(!(work.flags & PLAYER_BALL));
    jump(KNUCKLES_CHARGED - 1);
    CHECK(work.mode == KNUCKLES_JUMP);
    CHECK(CHARGE(&record) == -1);
    CHECK((work.flags & PLAYER_ATTACKING) == PLAYER_ATTACKING);
    return 0;
}
