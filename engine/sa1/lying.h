/* the pieces of an act's land that lie on a solid one: signs on a wall, a carpet on a floor, foam on the sand. lying.c
 * finds them as the land loads, and records.c names their materials SA_MAT_LYING. it asks nothing of the game's headers */
#ifndef SA1_LYING_H
#define SA1_LYING_H

#include <stdint.h>

/* a piece: the triangles one meshset of a model draws, with their corners and their points' normals in the world.
 * model names the model, and material its material's place in the model's list, below 64. blends: it is see-through */
void lying_piece(const void *model, uint32_t material, int blends);
void lying_triangle(const float at[3][3], const float normal[3]);

/* the triangles from here on are of this strip, a number of the caller's among all of the model's */
void lying_strip(uint32_t strip);

/* find which pieces lie on solid ones, and let go of the triangles. it returns how many materials do, or strips of them do */
uint32_t lying_find(void);

/* a bit for each material of model that lies on another piece */
uint64_t lying_of(const void *model);

/* a bit for each of those that doesn't, but for some strips of it, and whether one of these is strip */
uint64_t lying_partly(const void *model);
int lying_strip_of(const void *model, uint32_t strip);

/* forget the land */
void lying_clear(void);

#endif
