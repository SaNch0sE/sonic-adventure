/* the pad the camera's step reads (engine/sa1/camera_pad.c), over a pad of the
 * test's own. the d-pad's bits leave it, the camera's sides come in, and the
 * game's pad is back afterwards. it returns 0, or 1 with each failed line */
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "../sa1/camera_pad.c"
#pragma clang diagnostic pop

PDS_PERIPHERAL pad_records[8];
static PDS_PERIPHERAL pad;
PDS_PERIPHERAL *per_info[PAD_PORTS] = {&pad};
static int mode;
int port_camera_sides = -1;
static Bool enabled = TRUE;
static int failures;

int camera_get_mode(void)
{
    return mode;
}
Bool pad_is_enabled(void)
{
    return enabled;
}
Bool pad_player_is_enabled(Uint8 player)
{
    return player == 0;
}

#define CHECK(c) ((c) ? (void)0 : (void)(failures++, printf("camera_pad: line %d: %s\n", __LINE__, #c)))
#define EVERY (PAD_DIRECTIONS | TURN)

/* a step of the camera with buttons held and the camera's sides: what it reads */
static PDS_PERIPHERAL step(Uint32 on, int sides)
{
    PDS_PERIPHERAL before, seen;

    memset(&pad, 0, sizeof pad);
    pad.on = on;
    pad.press = on;
    pad.off = ~on;
    pad_records[0] = before = pad;
    port_camera_sides = sides;
    port_camera_pad(TRUE);
    seen = pad;
    CHECK(memcmp(&pad, &pad_records[0], sizeof pad) == 0);
    port_camera_pad(FALSE);
    CHECK(memcmp(&pad, &before, sizeof pad) == 0 && memcmp(&pad_records[0], &before, sizeof pad) == 0);
    return seen;
}

int main(void)
{
    PDS_PERIPHERAL p;

    mode = CAMERA_MODE_FOLLOW;
    /* no live pad tells the sides, as with a script of keys: the pad as it is */
    CHECK(step(PDD_DGT_KU, -1).on == PDD_DGT_KU);
    /* the d-pad walks: the camera sees none of it */
    CHECK((step(0, 0).on & EVERY) == 0);
    CHECK((step(PDD_DGT_KU | PDD_DGT_KL | PDD_DGT_TA, 0).on) == PDD_DGT_TA);
    /* up starts a look round, or zooms once in the garden */
    p = step(0, CAMERA_UP);
    CHECK(p.on == PDD_DGT_KU && p.press == PDD_DGT_KU);
    p = step(0, CAMERA_UP);
    CHECK(p.on == PDD_DGT_KU && p.press == 0);
    /* left and right turn as L and R do, the triggers' depth with them */
    p = step(PDD_DGT_KL, CAMERA_LEFT | CAMERA_TURN_LEFT);
    CHECK(p.on == PDD_DGT_TL && p.l == 255 && p.r == 0);
    p = step(0, CAMERA_RIGHT | CAMERA_TURN_RIGHT);
    CHECK(p.on == PDD_DGT_TR && p.r == 255 && p.l == 0);
    /* a stick turned about in the Controls tab holds R at its left, and L with it would undo the turn */
    p = step(PDD_DGT_TR, CAMERA_LEFT | CAMERA_TURN_RIGHT);
    CHECK((p.on & TURN) == PDD_DGT_TR && p.l == 0);
    /* and L itself still does */
    CHECK(step(PDD_DGT_TL, 0).on == PDD_DGT_TL);
    /* a look round turns by the d-pad's own sides */
    mode = CAMERA_MODE_SURVEY;
    CHECK(step(0, CAMERA_LEFT | CAMERA_DOWN | CAMERA_TURN_RIGHT).on == (PDD_DGT_KL | PDD_DGT_KD));
    mode = CAMERA_MODE_FOLLOW;
    /* in an event the pads move nothing, and what is still held after it is no press */
    enabled = FALSE;
    CHECK(step(PDD_DGT_KU, CAMERA_UP).on == PDD_DGT_KU);
    enabled = TRUE;
    CHECK(step(0, CAMERA_UP).press == 0);
    if (!failures) {
        printf("camera_pad: ok\n");
    }
    return failures != 0;
}
