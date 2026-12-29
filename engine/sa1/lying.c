/* the game's artists laid signs 0.01 in front of their walls. the PowerVR tells such a gap apart at any distance. a GPU
 * that rounds a triangle's corners to a part of a pixel, as the Vita's does, moves each surface by that part. on a wall
 * seen aslant this is worth more depth than the gap, and the wall shows through its signs, in other places as the camera
 * moves. a backend cures it by drawing such a piece a pixel's worth of its slope nearer. it can do so only where the
 * piece is the front one of the two, so this looks for pieces that face as the surface under them does and lie a little
 * before it. a piece behind a surface, or turned from it, is hidden there, and has to stay so. a see-through piece that
 * touches a solid one, in its very plane or leaning on it, as foam on wet sand, is the front one too: it was made to be
 * seen on it */
#include "lying.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* how far before the other a piece may lie. two solid ones in one plane have no front one */
#define NEAREST 0.002F
#define FARTHEST 0.05F
#define ALIKE 0.999F /* the least cosine between their normals */
/* the most steps the search takes, each a triangle held to a box or to another. the game's lands take up to 1.9 million. a
 * land past it, as a thousand pieces in one place, keeps what was found by then */
#define STEPS 4000000U

struct triangle {
    float at[3][3];
    float normal[3], plane, area;
    float backed; /* how much of it has another close behind */
    uint32_t near; /* compare_pieces's list, from its piece's first on */
    uint32_t strip;
};
/* a run of a piece's triangles. a meshset's lie one beside another, so each run keeps to a small box, where a whole piece
 * may reach over the act */
#define RUN 16
struct piece {
    const void *model;
    uint32_t material, first, count, whole; /* whole: which piece it is a run of */
    int blends;
    float low[3], high[3];
};
/* what a model's material came to, or a strip of it: the area of its triangles, and of those that lie on another piece */
struct sum {
    const void *model;
    uint32_t material, strip;
    float whole, lying;
};
struct lying {
    const void *model;
    uint64_t materials, partly;
};

static struct triangle *triangles;
static struct piece *pieces;
static uint32_t triangle_count, triangle_room, piece_count, piece_room;
static uint32_t steps, given; /* given: the pieces */
static uint32_t strip_now;
static int no_room; /* some of the land found no memory, so none of it is looked at */

/* the models found, in a table of open places, a power of two of them. most lands have none, and no table */
static struct lying *found;
static uint32_t found_places;

/* the strips that lie, of the materials that don't, in by_strip's order. the ripples on the walls of the pond before Ice Cap
 * are one material: the lower strip is in the rock's plane, and the upper one slopes from there to behind the rock. moved
 * nearer it would show there, and where neither is moved the lower one tears */
static struct sum *strips;
static uint32_t strip_count;

/* the game's build takes fminf and fmaxf for calls of the library, and a land needs millions */
static inline float less(float a, float b)
{
    return a < b ? a : b;
}

static inline float more(float a, float b)
{
    return a > b ? a : b;
}

static int grow(void **at, uint32_t *room, uint32_t count, size_t size)
{
    uint32_t wanted = *room ? *room * 2 : 256;
    void *more;

    if (count < *room) {
        return 1;
    }
    more = realloc(*at, wanted * size);
    if (!more) {
        no_room = 1;
        return 0;
    }
    *at = more;
    *room = wanted;
    return 1;
}

static void run_begin(const void *model, uint32_t material, int blends)
{
    struct piece *piece;

    if (piece_count && pieces[piece_count - 1].count == 0) {
        piece_count--;
    }
    if (no_room || !grow((void **)&pieces, &piece_room, piece_count, sizeof *pieces)) {
        return;
    }
    piece = &pieces[piece_count++];
    *piece = (struct piece){.model = model, .material = material, .first = triangle_count, .whole = given, .blends = blends};
    for (int i = 0; i < 3; i++) {
        piece->low[i] = INFINITY;
        piece->high[i] = -INFINITY;
    }
}

void lying_piece(const void *model, uint32_t material, int blends)
{
    given++;
    run_begin(model, material, blends);
}

void lying_strip(uint32_t strip)
{
    strip_now = strip;
}

void lying_triangle(const float at[3][3], const float normal[3])
{
    struct piece *piece;
    struct triangle *t;
    float a[3], b[3], n[3], length;

    if (no_room || !piece_count) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        a[i] = at[1][i] - at[0][i];
        b[i] = at[2][i] - at[0][i];
    }
    for (int i = 0; i < 3; i++) {
        n[i] = a[(i + 1) % 3] * b[(i + 2) % 3] - a[(i + 2) % 3] * b[(i + 1) % 3];
    }
    length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(length > 1e-3F) || !grow((void **)&triangles, &triangle_room, triangle_count, sizeof *triangles)) {
        return;
    }
    piece = &pieces[piece_count - 1];
    if (piece->count == RUN) {
        run_begin(piece->model, piece->material, piece->blends);
        piece = &pieces[piece_count - 1];
        if (no_room) {
            return;
        }
    }
    t = &triangles[triangle_count++];
    piece->count++;
    memcpy(t->at, at, sizeof t->at);
    t->area = length / 2;
    t->backed = 0;
    t->strip = strip_now;
    /* a strip's triangles wind either way, so the side they show is the one their points' normals look to */
    if (n[0] * normal[0] + n[1] * normal[1] + n[2] * normal[2] < 0) {
        length = -length;
    }
    t->plane = 0;
    for (int i = 0; i < 3; i++) {
        t->normal[i] = n[i] / length;
        t->plane += t->normal[i] * at[0][i];
        for (int k = 0; k < 3; k++) {
            piece->low[i] = less(piece->low[i], at[k][i]);
            piece->high[i] = more(piece->high[i], at[k][i]);
        }
    }
}

static int within(const struct triangle *t, const float low[3], const float high[3])
{
    for (int i = 0; i < 3; i++) {
        if (less(t->at[0][i], less(t->at[1][i], t->at[2][i])) > high[i] ||
            more(t->at[0][i], more(t->at[1][i], t->at[2][i])) < low[i]) {
            return 0;
        }
    }
    return 1;
}

/* whether a side of one parts it from the other, as seen along the axis their normals lie nearest to. two that only
 * touch along a side are parted */
static int parted(const struct triangle *one, const struct triangle *other, int u, int v)
{
    for (int k = 0; k < 3; k++) {
        const float *a = one->at[k], *b = one->at[(k + 1) % 3], *c = one->at[(k + 2) % 3];
        float along[2] = {b[u] - a[u], b[v] - a[v]};
        float side = along[0] * (c[v] - a[v]) - along[1] * (c[u] - a[u]), most = -INFINITY;

        for (int j = 0; j < 3; j++) {
            float reach = along[0] * (other->at[j][v] - a[v]) - along[1] * (other->at[j][u] - a[u]);

            most = more(most, side < 0 ? -reach : reach);
        }
        if (most <= 0.05F * sqrtf(along[0] * along[0] + along[1] * along[1])) {
            return 1;
        }
    }
    return 0;
}

/* of two that face alike, the one that lies on the other, if either does, is backed by it, by the smaller's area at most:
 * a wall with a little thing behind it is no sign. the larger's plane is the surer. blends is the see-through one, or
 * null */
static void compare(struct triangle *one, struct triangle *other, const struct triangle *blends)
{
    struct triangle *large = one->area > other->area ? one : other, *small = large == one ? other : one;
    const float *n = large->normal;
    float least = INFINITY, most = -INFINITY;
    int axis = 0, front; /* 1: the smaller, -1: the larger */

    for (int k = 0; k < 3; k++) {
        float gap = n[0] * small->at[k][0] + n[1] * small->at[k][1] + n[2] * small->at[k][2] - large->plane;

        least = less(least, gap);
        most = more(most, gap);
    }
    front = least >= NEAREST && most <= FARTHEST ? 1 : most <= -NEAREST && least >= -FARTHEST ? -1 : 0;
    if (blends) {
        /* a solid one has nothing to lie on here. the see-through one may rise from where it touches, as far as ALIKE lets
         * it */
        front = blends == small ? (least > -NEAREST && least <= FARTHEST) : -(most < NEAREST && most >= -FARTHEST);
    }
    if (front == 0) {
        return;
    }
    axis = fabsf(n[1]) > fabsf(n[axis]) ? 1 : axis;
    axis = fabsf(n[2]) > fabsf(n[axis]) ? 2 : axis;
    if (parted(small, large, (axis + 1) % 3, (axis + 2) % 3) || parted(large, small, (axis + 1) % 3, (axis + 2) % 3)) {
        return;
    }
    (front > 0 ? small : large)->backed += small->area;
}

static void compare_pieces(const struct piece *one, const struct piece *other)
{
    float low[3], high[3];
    uint32_t near = 0;

    if (one->whole == other->whole || (one->blends && other->blends)) {
        return;
    }

    for (int i = 0; i < 3; i++) {
        low[i] = more(one->low[i], other->low[i]) - FARTHEST;
        high[i] = less(one->high[i], other->high[i]) + FARTHEST;
    }
    /* only what lies in the box both share can touch */
    steps += one->count + other->count;
    for (uint32_t k = 0; k < other->count; k++) {
        if (within(&triangles[other->first + k], low, high)) {
            triangles[other->first + near++].near = other->first + k;
        }
    }
    if (!near) {
        return;
    }
    for (uint32_t i = 0; i < one->count; i++) {
        struct triangle *t = &triangles[one->first + i];

        if (!within(t, low, high)) {
            continue;
        }
        steps += near;
        for (uint32_t k = 0; k < near; k++) {
            struct triangle *with = &triangles[triangles[other->first + k].near];

            /* the cheapest question first: few pairs face the same way */
            if (t->normal[0] * with->normal[0] + t->normal[1] * with->normal[1] + t->normal[2] * with->normal[2] >= ALIKE) {
                compare(t, with, one->blends ? t : other->blends ? with : NULL);
            }
        }
    }
}

static int from_left(const void *a, const void *b)
{
    float one = ((const struct piece *)a)->low[0], other = ((const struct piece *)b)->low[0];

    return (one > other) - (one < other);
}

static int by_material(const void *a, const void *b)
{
    const struct sum *one = a, *other = b;

    if (one->model != other->model) {
        return one->model < other->model ? -1 : 1;
    }
    return (one->material > other->material) - (one->material < other->material);
}

static int by_strip(const void *a, const void *b)
{
    const struct sum *one = a, *other = b;

    if (one->model != other->model) {
        return one->model < other->model ? -1 : 1;
    }
    return (one->strip > other->strip) - (one->strip < other->strip);
}

/* sort sums, and make one of those that order holds for the same. it returns how many are left */
static uint32_t gather(struct sum *sums, uint32_t given_sums, int (*order)(const void *, const void *))
{
    uint32_t count = 0;

    qsort(sums, given_sums, sizeof *sums, order);
    for (uint32_t i = 0; i < given_sums; i++) {
        if (count && order(&sums[count - 1], &sums[i]) == 0) {
            sums[count - 1].whole += sums[i].whole;
            sums[count - 1].lying += sums[i].lying;
        } else {
            sums[count++] = sums[i];
        }
    }
    return count;
}

/* at least half its area lies */
static int lies(const struct sum *sum)
{
    return sum->lying > 0 && sum->lying * 2 >= sum->whole;
}

static struct lying *place_of(const void *model)
{
    uint32_t at = (uint32_t)((uintptr_t)model / 4) * 2654435761U >> 7;

    for (at &= found_places - 1; found[at].model && found[at].model != model; at = (at + 1) & (found_places - 1)) {
    }
    return &found[at];
}

/* the strips that lie, of the count materials of sums that don't. with no room for them there are none */
static void keep_strips(const struct sum *sums, uint32_t count)
{
    uint32_t taken = 0;

    strips = malloc(triangle_count * sizeof *strips);
    for (uint32_t i = 0; strips && i < piece_count; i++) {
        const struct sum key = {.model = pieces[i].model, .material = pieces[i].material};
        const struct sum *sum = bsearch(&key, sums, count, sizeof *sums, by_material);

        if (!sum || !(sum->lying > 0) || lies(sum)) {
            continue;
        }
        for (uint32_t k = 0; k < pieces[i].count; k++) {
            const struct triangle *t = &triangles[pieces[i].first + k];

            strips[taken] = key;
            strips[taken].strip = t->strip;
            strips[taken].whole = t->area;
            strips[taken++].lying = less(t->backed, t->area);
        }
    }
    taken = strips ? gather(strips, taken, by_strip) : 0;
    for (uint32_t i = 0; i < taken; i++) {
        if (lies(&strips[i])) {
            strips[strip_count++] = strips[i];
        }
    }
}

/* a material lies where at least half its area does: the backend moves all that a material draws. of one that doesn't, the
 * strips that do are kept apart */
static uint32_t keep(void)
{
    struct sum *sums = malloc(piece_count * sizeof *sums);
    uint32_t count, kept = 0;

    if (!sums) {
        return 0;
    }
    for (uint32_t i = 0; i < piece_count; i++) {
        sums[i] = (struct sum){.model = pieces[i].model, .material = pieces[i].material};
        for (uint32_t k = 0; k < pieces[i].count; k++) {
            const struct triangle *t = &triangles[pieces[i].first + k];

            sums[i].whole += t->area;
            sums[i].lying += less(t->backed, t->area);
        }
    }
    count = gather(sums, piece_count, by_material);
    keep_strips(sums, count);
    for (uint32_t i = 0; i < count; i++) {
        if (lies(&sums[i])) {
            sums[kept++] = sums[i];
        }
    }
    for (found_places = 16; found_places < (kept + strip_count) * 4; found_places *= 2) {
    }
    found = kept + strip_count ? calloc(found_places, sizeof *found) : NULL;
    for (uint32_t i = 0; found && i < kept; i++) {
        struct lying *at = place_of(sums[i].model);

        at->model = sums[i].model;
        at->materials |= (uint64_t)1 << sums[i].material;
    }
    for (uint32_t i = 0; found && i < strip_count; i++) {
        struct lying *at = place_of(strips[i].model);
        const uint64_t bit = (uint64_t)1 << strips[i].material;

        at->model = strips[i].model;
        kept += !(at->partly & bit);
        at->partly |= bit;
    }
    free(sums);
    return found ? kept : 0;
}

void lying_clear(void)
{
    free(found);
    free(strips);
    found = NULL;
    strips = NULL;
    strip_count = 0;
}

uint32_t lying_find(void)
{
    uint32_t kept = 0;

    if (piece_count && pieces[piece_count - 1].count == 0) {
        piece_count--;
    }
    lying_clear();
    if (!no_room && piece_count) {
        qsort(pieces, piece_count, sizeof *pieces, from_left);
        steps = 0;
        for (uint32_t i = 0; i < piece_count && steps < STEPS; i++) {
            const struct piece *one = &pieces[i];

            for (uint32_t k = i + 1; k < piece_count && steps < STEPS && pieces[k].low[0] <= one->high[0] + FARTHEST; k++) {
                const struct piece *other = &pieces[k];

                if (other->low[1] <= one->high[1] + FARTHEST && one->low[1] <= other->high[1] + FARTHEST &&
                    other->low[2] <= one->high[2] + FARTHEST && one->low[2] <= other->high[2] + FARTHEST) {
                    compare_pieces(one, other);
                }
            }
        }
        kept = keep();
    }
    free(triangles);
    free(pieces);
    triangles = NULL;
    pieces = NULL;
    triangle_count = triangle_room = piece_count = piece_room = 0;
    no_room = 0;
    given = 0;
    return kept;
}

uint64_t lying_of(const void *model)
{
    return found ? place_of(model)->materials : 0;
}

uint64_t lying_partly(const void *model)
{
    return found ? place_of(model)->partly : 0;
}

int lying_strip_of(const void *model, uint32_t strip)
{
    const struct sum key = {.model = model, .strip = strip};

    return strip_count && bsearch(&key, strips, strip_count, sizeof *strips, by_strip);
}
