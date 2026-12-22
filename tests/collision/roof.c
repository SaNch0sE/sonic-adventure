/* a player under a wide rectangle stays under it, however fast it rises, and
 * one that runs into its side is still pushed out of that side. no angle is
 * turned here, so Ninja's matrix calls may do nothing */
#include <assert.h>
#include <math.h>
#include <string.h>

#include "../../src/collision/collision.c"

#define RADIUS 4.0F

Sint8 debug_hidden = -1;
NJS_MATRIX _unit_matrix_;
static NJS_POINT3 before;

Bool player_get_history(Uint8 player, int steps, NJS_POINT3 *pos, struct angles *ang)
{
    *pos = before;
    return TRUE;
}
Bool player_set_history(Uint8 player, int steps, NJS_POINT3 *pos, struct angles *ang)
{
    return TRUE;
}
Float njSqrt(Float n)
{
    return sqrtf(n);
}
Float njSin(Angle ang)
{
    assert(ang == 0);
    return 0.0F;
}
Float njCos(Angle ang)
{
    assert(ang == 0);
    return 1.0F;
}
void njUnitMatrix(NJS_MATRIX *m)
{
}
void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *from, NJS_VECTOR *to)
{
    *to = *from;
}
Bool njPushMatrix(NJS_MATRIX *m)
{
    return TRUE;
}
Bool njPopMatrix(Uint32 n)
{
    return TRUE;
}
void njTranslateV(NJS_MATRIX *m, NJS_VECTOR *v)
{
}
void njRotateY(NJS_MATRIX *m, Angle ang)
{
}
void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *from, NJS_POINT3 *to) 
{
    *to = *from;
}

/* sweep a player from one place to another against a box at the origin, and
 * return the place it is left at */
static NJS_POINT3 sweep(NJS_POINT3 from, NJS_POINT3 to, Float half, Float tall)
{
    struct task player = {0}, wall = {0};
    /* the player's own fields follow its work */
    static union {
        struct task_work work;
        char room[sizeof(struct task_work) + sizeof(struct player_vars)];
    } mine_room;
    struct task_work wall_work = {0};
    struct collision_shape shape = {0}, box = {0};
    struct collision_work mine = {0}, its = {0};

    memset(&mine_room, 0, sizeof(mine_room));
    player.work = &mine_room.work;
    wall.work = &wall_work;
    shape.radius = RADIUS;
    box.radius = box.size_z = half;
    box.size_y = tall;
    box.push = PUSH_ALL;
    box.flags = SHAPE_RECTANGLE;
    mine.owner = &player;
    mine.shapes = &shape;
    mine.kind = COLLISION_PLAYER;
    its.owner = &wall;
    its.shapes = &box;
    its.kind = COLLISION_WALL;
    before = from;
    mine_room.work.pos = to;
    collide_sweep_rectangle(&mine, &its);
    return mine_room.work.pos;
}

int main(void)
{
    const Float under = -20.0F - (RADIUS * 2.0F) + 0.01F;
    Float rise;
    NJS_POINT3 end;

    /* at the bottom already, off its middle, rising faster and faster */
    for (rise = 0.5F; rise < 16.0F; rise += 0.25F) {
        end = sweep((NJS_POINT3){50.0F, under, 10.0F}, (NJS_POINT3){50.0F, under + rise, 10.0F}, 200.0F, 20.0F);
        assert(end.x == 50.0F && end.z == 10.0F);
        assert(fabsf(end.y - under) < 0.001F);
    }
    /* into its side at half its height */
    end = sweep((NJS_POINT3){210.0F, -RADIUS, 0.0F}, (NJS_POINT3){202.0F, -RADIUS, 0.0F}, 200.0F, 20.0F);
    assert(end.x > 203.0F && end.y == -RADIUS);
    /* a small box pushes the player out as the image's does */
    end = sweep((NJS_POINT3){5.0F, under, 1.0F}, (NJS_POINT3){5.0F, under + 3.0F, 1.0F}, 10.0F, 20.0F);
    assert(end.x > 13.0F);
    return 0;
}
