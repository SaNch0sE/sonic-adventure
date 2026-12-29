#include "behind.h"

#include <math.h>
#include <string.h>

#define STRIPS 32 /* of the screen, across and down */
#define DEEP 48 /* the most triangles waiting for one another */
#define LEVEL 1e-4F /* two depths this near each other, for their size, are level */

static int16_t left[BEHIND_MOST], top[BEHIND_MOST], right[BEHIND_MOST], bottom[BEHIND_MOST];
static uint8_t kinds[BEHIND_MOST], state[BEHIND_MOST], known[BEHIND_MOST];
static uint32_t places[BEHIND_MOST], count;
static float lows[BEHIND_MOST], highs[BEHIND_MOST];
static float rest_high[BEHIND_MOST + 1]; /* the farthest any from here on reaches */
/* what is known of a triangle once a pair needs it: its corners on the screen in pixels, each one's 1 over its depth, and
 * that as a sum over the screen: a * x + b * y + c */
static struct seen {
    float x[3], y[3], over[3], a, b, c;
    int gone; /* its corners are */
} seen[BEHIND_MOST];
struct behind_told behind_told;

static uint32_t behind_sizes[BEHIND_SIZES]; /* how many of each */
static const struct order_place *from;
static uint32_t made, head;
static uint16_t drawn[BEHIND_MOST]; /* them as they are to be drawn */
static uint16_t ends[BEHIND_MOST]; /* how many are drawn by the time each one's place is past */
/* 32 triangles, a bit each: those whose left, top, right and bottom edges lie in a strip, those of each kind, and those
 * drawn. strips_make then adds the strips up. a triangle needs a few of these at the most, and the next one the same: by
 * strips first, each took the cache another line */
static struct bits {
    uint32_t edges[4][STRIPS], of_kind[3], done;
} table[(BEHIND_MOST + 31) / 32];
static uint32_t words;
static int (*corners)(uint32_t item, float corner[3][3]);

void behind_clear(void)
{
    count = 0;
    memset(behind_sizes, 0, sizeof behind_sizes);
    memset(&behind_told, 0, sizeof behind_told);
}

typedef int16_t halves __attribute__((vector_size(8)));
typedef int32_t whole __attribute__((vector_size(16)));
typedef float real __attribute__((vector_size(16)));

/* the 5000 triangles of a heavy picture took the Vita 1.4 ms one by one */
void behind_count(const int16_t *box, uint32_t stride, uint32_t total, uint8_t *sizes)
{
    const uint8_t *at = (const uint8_t *)box;

    for (uint32_t i = 0; i < total; i += 4, at += stride * 4) {
        halves b[4], left_top[2], right_bottom[2], wide, high;
        whole area, size;

        __builtin_prefetch(at + stride * 12);
        __builtin_prefetch(at + stride * 14);
        for (int k = 0; k < 4; k++) {
            memcpy(&b[k], at + stride * (uint32_t)k, sizeof b[k]);
        }
        for (int k = 0; k < 2; k++) {
            left_top[k] = __builtin_shufflevector(b[k * 2], b[k * 2 + 1], 0, 4, 1, 5);
            right_bottom[k] = __builtin_shufflevector(b[k * 2], b[k * 2 + 1], 2, 6, 3, 7);
        }
#define PAIRS(of, a, b) __builtin_shufflevector(of[0], of[1], a, b, a + 4, b + 4)
#define EACH(value) ((halves){value, value, value, value})
        wide = __builtin_elementwise_min(PAIRS(right_bottom, 0, 1) - EACH(2), EACH(363)) -
               __builtin_elementwise_max(PAIRS(left_top, 0, 1) + EACH(2), EACH(-363));
        high = __builtin_elementwise_min(PAIRS(right_bottom, 2, 3) - EACH(2), EACH(272)) -
               __builtin_elementwise_max(PAIRS(left_top, 2, 3) + EACH(2), EACH(-272));
        wide = __builtin_elementwise_max(wide, EACH(0));
        high = __builtin_elementwise_max(high, EACH(0));
        area = __builtin_convertvector(wide, whole) * __builtin_convertvector(high, whole);
        /* a float's exponent and its first two bits after: four sizes to each doubling */
        size = (whole)__builtin_convertvector(area, real);
        size = ((size >> 21) - 127 * 4) & (area >= BEHIND_LEAST);
        for (int k = 0; k < 4; k++) {
            sizes[i + (uint32_t)k] = (uint8_t)size[k];
        }
    }
    for (uint32_t i = 0; i < total; i++) {
        behind_sizes[sizes[i]]++;
    }
}

uint8_t behind_wanted(void)
{
    uint32_t size = BEHIND_SIZES - 1;

    for (uint32_t all = behind_sizes[size]; size > 1 && all + behind_sizes[size - 1] <= BEHIND_WANTED; size--) {
        all += behind_sizes[size - 1];
    }
    return (uint8_t)size;
}

void behind_add(uint32_t place, const int16_t box[4], int kind, float low, float high)
{
    if (count == BEHIND_MOST) {
        return;
    }
    left[count] = box[0];
    top[count] = box[1];
    right[count] = box[2];
    bottom[count] = box[3];
    kinds[count] = (uint8_t)kind;
    lows[count] = low;
    highs[count] = high;
    places[count++] = place;
}

static const struct seen *see(uint32_t i)
{
    struct seen *s = &seen[i];
    float at[3][3], x1, y1, x2, y2, w1, w2, area;

    if (known[i]) {
        return s;
    }
    known[i] = 1;
    s->gone = !corners(from[places[i]].item, at);
    if (s->gone) {
        return s;
    }
    for (int k = 0; k < 3; k++) {
        s->over[k] = 1.0F / at[k][2];
        s->x[k] = at[k][0] * s->over[k] * 363.0F;
        s->y[k] = at[k][1] * s->over[k] * 272.0F;
    }
    x1 = s->x[1] - s->x[0], y1 = s->y[1] - s->y[0], w1 = s->over[1] - s->over[0];
    x2 = s->x[2] - s->x[0], y2 = s->y[2] - s->y[0], w2 = s->over[2] - s->over[0];
    area = x1 * y2 - x2 * y1;
    area = fabsf(area) > 1e-6F ? 1.0F / area : 0.0F;
    s->a = (w1 * y2 - w2 * y1) * area;
    s->b = (x1 * w2 - x2 * w1) * area;
    s->c = s->over[0] - s->a * s->x[0] - s->b * s->y[0];
    return s;
}

/* how much nearer than the plane of p, for its size, the nearest and the farthest of q's corners lie */
static void beyond(const struct seen *p, const struct seen *q, float *least, float *most)
{
    *least = 1e30F;
    *most = -1e30F;
    for (int k = 0; k < 3; k++) {
        const float past = q->over[k] - (p->a * q->x[k] + p->b * q->y[k] + p->c), by = past / q->over[k];

        *least = by < *least ? by : *least;
        *most = by > *most ? by : *most;
    }
}

/* whether b lies behind a where both show: over most of the depth between them, where they cross */
static int behind(uint32_t a, uint32_t b)
{
    const struct seen *p = see(a), *q = see(b);
    float x[2][9], y[2][9], least, most, low = 0, high = 0, area = 0, turn;
    int n = 3, in = 0;

    behind_told.tests++;
    if (p->gone || q->gone) {
        return 0;
    }
    beyond(p, q, &least, &most);
    if (least > -LEVEL) {
        return 0; /* all of b on the eye's side of a's plane, or level */
    }
    beyond(q, p, &least, &most);
    if (most < LEVEL) {
        return 0; /* all of a past b's */
    }
    behind_told.clips++;
    memcpy(x[0], p->x, sizeof p->x);
    memcpy(y[0], p->y, sizeof p->y);
    turn = (q->x[1] - q->x[0]) * (q->y[2] - q->y[0]) - (q->x[2] - q->x[0]) * (q->y[1] - q->y[0]);
    turn = turn < 0 ? -1.0F : 1.0F;
    /* the part of a inside each of b's edges */
    for (int e = 0; e < 3; e++) {
        const int f = e == 2 ? 0 : e + 1;
        const float ex = (q->x[f] - q->x[e]) * turn, ey = (q->y[f] - q->y[e]) * turn;
        float inside[9];
        int m = 0;

        for (int i = 0; i < n; i++) {
            inside[i] = ex * (y[in][i] - q->y[e]) - ey * (x[in][i] - q->x[e]);
        }
        for (int i = 0; i < n; i++) {
            const int j = i + 1 < n ? i + 1 : 0;

            if (inside[i] > 0) {
                x[!in][m] = x[in][i];
                y[!in][m++] = y[in][i];
            }
            if ((inside[i] > 0) != (inside[j] > 0)) {
                const float part = inside[i] / (inside[i] - inside[j]);

                x[!in][m] = x[in][i] + (x[in][j] - x[in][i]) * part;
                y[!in][m++] = y[in][i] + (y[in][j] - y[in][i]) * part;
            }
        }
        in = !in;
        n = m;
        if (n < 3) {
            return 0;
        }
    }
    for (int i = 0; i < n; i++) {
        const int j = i + 1 < n ? i + 1 : 0;
        const float at_a = p->a * x[in][i] + p->b * y[in][i] + p->c, at_b = q->a * x[in][i] + q->b * y[in][i] + q->c;
        const float by = (at_a - at_b) / (at_a > at_b ? at_a : at_b);

        area += x[in][i] * y[in][j] - x[in][j] * y[in][i];
        low = by < low ? by : low;
        high = by > high ? by : high;
    }
    return fabsf(area) > 1.0F && high > LEVEL && high + low > 0;
}

static int32_t within(int32_t at, int32_t edge)
{
    return at < -edge ? -edge : at > edge ? edge : at;
}

/* the strip of the screen an edge at x lies in, where the screen's half is so wide */
static uint32_t strip(int32_t x, int32_t half)
{
    return (uint32_t)(within(x, half) + half) * STRIPS / (uint32_t)(2 * half + 1);
}

/* the strips each box begins and ends in, so that the boxes in a triangle's reach are four rows of bits at once: a loop
 * over them all, eight at a time, took the Vita 3 ms for 600 */
static void strips_make(void)
{
    words = (count + 31) / 32;
    memset(table, 0, words * sizeof *table);
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t bit = 1U << (k & 31);
        struct bits *t = &table[k / 32];

        t->of_kind[kinds[k]] |= bit;
        t->edges[0][strip(left[k], 363)] |= bit;
        t->edges[1][strip(top[k], 272)] |= bit;
        t->edges[2][strip(right[k], 363)] |= bit;
        t->edges[3][strip(bottom[k], 272)] |= bit;
    }
    /* those that begin in a strip or before it, and those that end in it or after */
    for (struct bits *t = table; t < table + words; t++) {
        for (uint32_t s = 1; s < STRIPS; s++) {
            t->edges[0][s] |= t->edges[0][s - 1];
            t->edges[1][s] |= t->edges[1][s - 1];
            t->edges[2][STRIPS - 1 - s] |= t->edges[2][STRIPS - s];
            t->edges[3][STRIPS - 1 - s] |= t->edges[3][STRIPS - s];
        }
    }
}

/* draw what waits behind i, and then i. deep counts those that wait for it */
static void draw(uint32_t i, int deep)
{
    /* two pixels to each side are the box's own, for the filter */
    const int16_t box[4] = {(int16_t)(left[i] + 4), (int16_t)(top[i] + 4), (int16_t)(right[i] - 4), (int16_t)(bottom[i] - 4)};
    const uint32_t begun_across = strip(box[2], 363), begun_down = strip(box[3], 272);
    const uint32_t open_across = strip(box[0], 363), open_down = strip(box[1], 272);

    state[i] = 1;
    for (uint32_t w = head / 32; w < words && rest_high[w * 32] > lows[i] && deep < DEEP; w++) {
        const struct bits *t = &table[w];
        uint32_t bits = t->edges[0][begun_across] & t->edges[1][begun_down] & t->edges[2][open_across] & t->edges[3][open_down] &
                        ~t->done;

        if (kinds[i] == BEHIND_ADDS) {
            bits &= ~t->of_kind[BEHIND_ADDS];
        } else if (kinds[i] == BEHIND_SOLID && w >= i / 32) { /* the solid ones after it */
            bits &= ~(t->of_kind[BEHIND_SOLID] & (w > i / 32 ? ~0U : ~0U << (i & 31)));
        }
        for (; bits; bits &= bits - 1) {
            const uint32_t j = w * 32 + (uint32_t)__builtin_ctz(bits);

            if (j == i || state[j] == 2 || highs[j] <= lows[i] || left[j] >= box[2] || right[j] <= box[0] || top[j] >= box[3] ||
                bottom[j] <= box[1]) {
                continue;
            }
            /* past the most tests, what lies wholly behind still goes first */
            if (behind_told.tests < BEHIND_TESTS ? !behind(i, j) : lows[j] < highs[i]) {
                continue;
            }
            if (state[j] == 1) {
                behind_told.circles++;
                continue;
            }
            behind_told.moved++;
            draw(j, deep + 1);
        }
    }
    state[i] = 2;
    table[i / 32].done |= 1U << (i & 31);
    drawn[made++] = (uint16_t)i;
}

void behind_apply(struct order_place *order, struct order_place *room, int (*at)(uint32_t item, float corner[3][3]))
{
    uint32_t first = 0, last = count - 1, n = 0;

    behind_told.looked = count;
    if (count < 2) {
        return;
    }
    from = order;
    corners = at;
    made = 0;
    rest_high[count] = 0;
    for (uint32_t k = count; k--;) {
        rest_high[k] = highs[k] > rest_high[k + 1] ? highs[k] : rest_high[k + 1];
    }
    strips_make();
    memset(state, 0, count);
    memset(known, 0, count);
    for (uint32_t i = 0; i < count; i++) {
        if (state[i] != 2) {
            head = i;
            draw(i, 0);
        }
        ends[i] = (uint16_t)made;
    }
    while (first < count && drawn[first] == first) {
        first++;
    }
    if (first == count) {
        return;
    }
    while (drawn[last] == last) {
        last--;
    }
    /* those not looked at stay where they are, between the others. the list is as it was up to the first that moved and
     * past the last: a few hundred places of some 5000, and all of them took the cache two lines for each eight */
    for (uint32_t i = places[first], k = first, next = first; next <= last; next++) {
        const uint32_t upto = places[next];

        memcpy(&room[n], &order[i], (upto - i) * sizeof *room);
        n += upto - i;
        i = upto + 1;
        for (; k < ends[next]; k++) {
            room[n++] = order[places[drawn[k]]];
        }
    }
    memcpy(&order[places[first]], room, n * sizeof *room);
}
