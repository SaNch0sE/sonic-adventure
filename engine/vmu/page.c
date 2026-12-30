/* see page.h. the body follows the shape of a VMU, drawn from nothing but the numbers here */
#include "page.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../sa1/hud_page.h"
#include "../sa1/vmu.h"
#include "../sa1/words.h"
#include "skin.h"
#include "vmu_core.h"

#define BLACK RGB(0, 0, 0)
#define PLAIN RGB(0x24, 0x28, 0x30)
#define FRAME RGB(0xe8, 0xea, 0xee)
#define FINGER 14 /* a finger is this much wider than what it means */

volatile int page_percent;

struct canvas {
    uint32_t *at;
    int w, h;
};

/* the hints: two rows of four upright, and one of eight sideways */
#define HINTS 8
#define HINT_ROW 78
#define HINT_SIDE 40 /* sideways, the row begins and ends this far in */
#define HINT_TALL 52
struct hint {
    const char *button, *does;
    unsigned touched; /* what a finger on it does */
};
static const struct hint hints[2][HINTS] = {
    {{TR("D-pad"), TR("Move"), 0},
     {TR("Cross"), "A", 0},
     {TR("Circle"), "B", 0},
     {TR("Start"), TR("Close"), VMU_BTN_MODE},
     {TR("Select"), TR("Sleep"), VMU_BTN_SLEEP},
     {TR("Triangle"), TR("Colors"), PAGE_COLORS},
     {TR("Square"), TR("Turn"), PAGE_TURN},
     {"L-R", TR("Change Skin"), PAGE_SKIN}},
    {{TR("Right stick"), TR("Move"), 0},
     {TR("Circle"), "A", 0},
     {TR("Triangle"), "B", 0},
     {TR("Cross"), TR("Colors"), PAGE_COLORS},
     {TR("Start"), TR("Close"), VMU_BTN_MODE},
     {TR("Select"), TR("Sleep"), VMU_BTN_SLEEP},
     {TR("Square"), TR("Turn"), PAGE_TURN},
     {"L-R", TR("Change Skin"), PAGE_SKIN}}};

/* the choice of the two ways to hold the Vita, beside the plain sideways screen: a Vita lying and one standing */
#define TURN_X 883
#define TURN_LYING 190
#define TURN_STANDING 282

static int width_of(struct page_kind kind)
{
    return kind.upright ? PAGE_SHORT : PAGE_LONG;
}

static int height_of(struct page_kind kind)
{
    return kind.upright ? PAGE_LONG : PAGE_SHORT;
}

static int columns_of(struct page_kind kind)
{
    return kind.upright ? 4 : HINTS;
}

static int hint_top(struct page_kind kind)
{
    return !kind.upright ? (kind.skin ? 469 : 484) : kind.skin ? 796 : 520;
}

struct page_screen page_screen(struct page_kind kind)
{
    const struct skin *body = kind.skin;

    if (body) {
        return (struct page_screen){body->screen_x, body->screen_y, body->zoom};
    }
    return kind.upright ? (struct page_screen){PAGE_SHORT / 2 - 24 * 10, 60, 10}
                        : (struct page_screen){PAGE_LONG / 2 - 24 * 13, 36, 13};
}

static uint32_t mix(uint32_t under, uint32_t over, unsigned cover)
{
    uint32_t out = 0xff000000U;

    for (int c = 0; c < 24; c += 8) {
        const unsigned a = under >> c & 255, b = over >> c & 255;

        out |= ((a * (255 - cover) + b * cover + 127) / 255) << c;
    }
    return out;
}

/* the page is worked out in blocks: most of them are of one kind as a whole */
#define BLOCK 16
#define HALF_ACROSS (BLOCK * 0.7072F) /* from a block's middle to its corner */

/* how far a point is from a shape's edge, less than 0 inside. an edge is as smooth as a pixel is wide */
typedef float shape(float x, float y, const float *of);

static float round_away(float x, float y, const float *of)
{
    return sqrtf((x - of[0]) * (x - of[0]) + (y - of[1]) * (y - of[1])) - of[2];
}

static float box_away(float x, float y, const float *of)
{
    const float dx = fabsf(x - (of[0] + of[2]) / 2) - (of[2] - of[0]) / 2 + of[4];
    const float dy = fabsf(y - (of[1] + of[3]) / 2) - (of[3] - of[1]) / 2 + of[4];

    return sqrtf(dx > 0 && dy > 0 ? dx * dx + dy * dy : 0) + (dx > 0 && dy > 0 ? 0 : dx > dy ? dx : dy) - of[4];
}

static float body_away(float x, float y, const float *of)
{
    const float middle = (of[0] + of[2]) / 2, across = (x - middle) / (middle - of[0]), bow = across * across * of[7];
    const int high = y < (of[1] + of[3]) / 2;

    return box_away(x, high ? y - bow : y + bow, (const float[]){of[0], of[1], of[2], of[3], high ? of[4] : x < middle ? of[5] : of[6]});
}

static float pill_away(float x, float y, const float *of)
{
    const float lx = of[2] - of[0], ly = of[3] - of[1], along = ((x - of[0]) * lx + (y - of[1]) * ly) / (lx * lx + ly * ly);
    const float t = along < 0 ? 0 : along > 1 ? 1 : along;

    return round_away(x, y, (const float[]){of[0] + lx * t, of[1] + ly * t, of[4]});
}

/* corners, and of[2 * corners] around them. a point is inside where a line from it crosses the edges an odd number of
 * times, so that the shape can go inward too */
static float corners_away(float x, float y, const float *of, int corners)
{
    float near = 1e12F;
    int inside = 0;

    for (int i = 0; i < corners; i++) {
        const float *a = of + 2 * i, *b = of + 2 * ((i + 1) % corners);
        const float lx = b[0] - a[0], ly = b[1] - a[1], ax = x - a[0], ay = y - a[1];
        const float along = (ax * lx + ay * ly) / (lx * lx + ly * ly), t = along < 0 ? 0 : along > 1 ? 1 : along;
        const float dx = ax - lx * t, dy = ay - ly * t, away = dx * dx + dy * dy;

        near = away < near ? away : near;
        if ((a[1] > y) != (b[1] > y) && ax < lx * ay / ly) {
            inside = !inside;
        }
    }
    near = sqrtf(near);
    return (inside ? -near : near) - of[2 * corners];
}

/* an outline as many short lines: each corner is a bend from one of its edges to the other */
#define BEND 9
struct curve {
    float of[2 * BEND * OUTLINE_CORNERS + 1];
    int corners;
};
static void curve_of(const struct outline *outline, struct curve *out)
{
    float *to = out->of;

    for (int i = 0; i < outline->count; i++) {
        const int16_t *at = outline->at[i], *from = outline->at[(i + outline->count - 1) % outline->count];
        const int16_t *next = outline->at[(i + 1) % outline->count];
        const float x = at[0], y = at[1], r = at[2];
        const float ax = from[0] - x, ay = from[1] - y, bx = next[0] - x, by = next[1] - y;
        const float a = r / sqrtf(ax * ax + ay * ay), b = r / sqrtf(bx * bx + by * by);

        for (int k = 0; k < (r > 0 ? BEND : 1); k++) {
            const float t = (float)k / (BEND - 1), before = (1 - t) * (1 - t) * a, after = t * t * b;

            *to++ = x + ax * before + bx * after;
            *to++ = y + ay * before + by * after;
        }
    }
    out->corners = (int)(to - out->of) / 2;
    *to = 0;
}

/* each pixel's way to the curve, in blocks. far from the edge a whole block is as far as its middle, near enough. close to it
 * only the few lines are asked that can be the nearest to a point of the block, and where a row crosses the curve is worked
 * out once for the row */
#define LINES (BEND * OUTLINE_CORNERS)
typedef void each_pixel(void *with, int x, int y, float away);
struct lines {
    int count;
    float x[LINES], y[LINES], lx[LINES], ly[LINES], per[LINES]; /* where each begins, how it goes, and one by its length's square */
    int crossings[BLOCK];
    float crossing[BLOCK][LINES];
};

static float line_away2(const struct lines *l, int i, float x, float y)
{
    const float ax = x - l->x[i], ay = y - l->y[i], along = (ax * l->lx[i] + ay * l->ly[i]) * l->per[i];
    const float t = along < 0 ? 0 : along > 1 ? 1 : along, dx = ax - l->lx[i] * t, dy = ay - l->ly[i] * t;

    return dx * dx + dy * dy;
}

static int inside(const struct lines *l, int row, float x)
{
    int in = 0;

    for (int i = 0; i < l->crossings[row]; i++) {
        in ^= x < l->crossing[row][i];
    }
    return in;
}

/* skip: a block outside is left out whole */
static void along_curve(int w, int h, const struct outline *outline, float reach, int skip, each_pixel *each, void *with)
{
    static struct lines l;
    static float away2[LINES];
    struct curve curve;

    curve_of(outline, &curve);
    l.count = 0;
    for (int i = 0; i < curve.corners; i++) {
        const float *a = curve.of + 2 * i, *b = curve.of + 2 * ((i + 1) % curve.corners);
        const float lx = b[0] - a[0], ly = b[1] - a[1], long2 = lx * lx + ly * ly;

        if (long2 > 1e-6F) { /* two bends can meet, with nothing between them */
            l.x[l.count] = a[0], l.y[l.count] = a[1], l.lx[l.count] = lx, l.ly[l.count] = ly;
            l.per[l.count++] = 1 / long2;
        }
    }
    for (int top = 0; top < h; top += BLOCK) {
        const int end = top + BLOCK < h ? top + BLOCK : h;

        for (int row = 0; row < BLOCK; row++) {
            const float y = (float)(top + row) + 0.5F;

            l.crossings[row] = 0;
            for (int i = 0; i < l.count; i++) {
                if ((l.y[i] > y) != (l.y[i] + l.ly[i] > y)) {
                    l.crossing[row][l.crossings[row]++] = l.x[i] + l.lx[i] * (y - l.y[i]) / l.ly[i];
                }
            }
        }
        for (int left = 0; left < w; left += BLOCK) {
            const int right = left + BLOCK < w ? left + BLOCK : w;
            float near2 = 1e12F, near, most;
            int close[LINES], closes = 0;

            for (int i = 0; i < l.count; i++) {
                away2[i] = line_away2(&l, i, (float)left + BLOCK / 2.0F, (float)top + BLOCK / 2.0F);
                near2 = away2[i] < near2 ? away2[i] : near2;
            }
            near = sqrtf(near2);
            if (near > reach + HALF_ACROSS) {
                /* no edge runs through it: its first pixel is on the side of them all */
                const float away = inside(&l, 0, (float)left + 0.5F) ? -near : near;

                for (int y = top; y < end && !(skip && away > 0); y++) {
                    for (int x = left; x < right; x++) {
                        each(with, x, y, away);
                    }
                }
                continue;
            }
            most = near + 2 * HALF_ACROSS + 0.01F;
            for (int i = 0; i < l.count; i++) {
                if (away2[i] <= most * most) {
                    close[closes++] = i;
                }
            }
            for (int y = top; y < end; y++) {
                for (int x = left; x < right; x++) {
                    float least2 = 1e12F;

                    for (int i = 0; i < closes; i++) {
                        const float away = line_away2(&l, close[i], (float)x + 0.5F, (float)y + 0.5F);

                        least2 = away < least2 ? away : least2;
                    }
                    each(with, x, y, inside(&l, y - top, (float)x + 0.5F) ? -sqrtf(least2) : sqrtf(least2));
                }
            }
        }
    }
}

static float four_away(float x, float y, const float *of)
{
    return corners_away(x, y, of, 4);
}

static float three_away(float x, float y, const float *of)
{
    return corners_away(x, y, of, 3);
}

static float part_of(float value)
{
    return value < 0 ? 0 : value > 1 ? 1 : value;
}

static inline void tint(struct canvas page, int x, int y, uint32_t color, float cover)
{
    uint32_t *at = &page.at[y * page.w + x];

    if (cover > 0.998F) {
        *at = color;
    } else if (cover > 0.002F) {
        *at = mix(*at, color, (unsigned)(cover * 255 + 0.5F));
    }
}

/* how far a block is as a whole: 1 where no pixel of it is in the shape, -1 where all are, and 0 where its edge can be near */
static int block_side(float middle, float reach)
{
    return middle > reach + HALF_ACROSS ? 1 : middle < -reach - HALF_ACROSS ? -1 : 0;
}

/* the shape in color, where the body is too if it is on one: on has how far each pixel is from the body's edge */
static void fill(struct canvas page, float left, float top, float right, float end, uint32_t color, shape *away, const float *of,
                 const float *on)
{
    const int x0 = left > 0 ? (int)left : 0, x1 = right + 1 < (float)page.w ? (int)right + 1 : page.w;
    const int y0 = top > 0 ? (int)top : 0, y1 = end + 1 < (float)page.h ? (int)end + 1 : page.h;

    for (int by = y0; by < y1; by += BLOCK) {
        for (int bx = x0; bx < x1; bx += BLOCK) {
            const int side = block_side(away((float)bx + BLOCK / 2.0F, (float)by + BLOCK / 2.0F, of), 1);

            for (int y = by; side < 1 && y < by + BLOCK && y < y1; y++) {
                for (int x = bx; x < bx + BLOCK && x < x1; x++) {
                    const float cover = side ? 1 : part_of(0.5F - away((float)x + 0.5F, (float)y + 0.5F, of));

                    tint(page, x, y, color, on && cover > 0 ? cover * part_of(0.5F - on[y * page.w + x]) : cover);
                }
            }
        }
    }
}

/* full in the middle, and nothing at 1 */
static float soft(float away)
{
    const float left = 1 - away * away;

    return left > 0 ? left * left : 0;
}

static void lay_words(struct canvas page, int middle, int top, const char *button, const char *does)
{
    static uint32_t words[HUD_PAGE_H][HUD_PAGE_W];

    hud_page_button(button, does, words);
    for (int y = 0; y < HINT_TALL; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            uint32_t *at = &page.at[(top + y) * page.w + middle - HUD_PAGE_W / 2 + x];

            *at = mix(*at, words[y][x], words[y][x] >> 24);
        }
    }
}

/* a word as printed on the body: its letters alone, without the edge that hints have. lean: in percent, as italics */
static void print(struct canvas page, int middle, int top, const char *word, int large, int lean, uint32_t color)
{
    static uint8_t cover[HUD_PAGE_H][HUD_PAGE_W];

    hud_text_cover(large, word, cover);
    for (int y = 0; y < 26 && top + y < page.h; y++) {
        const float shift = (float)(13 - y) * (float)lean / 100;
        const int whole = (int)floorf(shift);

        for (int x = 1; x < HUD_PAGE_W; x++) {
            const int px = middle - HUD_PAGE_W / 2 + x + whole;
            const float part = shift - (float)whole;

            if (px >= 0 && px < page.w) {
                tint(page, px, top + y, color, ((float)cover[y][x] * (1 - part) + (float)cover[y][x - 1] * part) / 255);
            }
        }
    }
}

static float least(float a, float b)
{
    return a < b ? a : b;
}

static float most(float a, float b)
{
    return a > b ? a : b;
}

/* what the parts so far are on, and around. the body's distances are worked out once, as each part and light asks them */
struct stand {
    float body[9], window[9];
    float *map;
    float reach; /* as far from its edge as a rim of this skin needs them right */
};

/* the kinds that are light: how much of their color each pixel of the body takes */
static void draw_light(struct canvas page, const struct part *part, const float *of, const struct stand *stand)
{
    const float turn = of[5] * 3.14159265F / 180, c = cosf(turn), s = sinf(turn), reach = most(of[2], of[3]);
    const int oval = part->kind == PART_LIGHT;
    const float *at = stand->window, out = at[8] + of[0] + of[1];
    const int band = part->kind == PART_BAND;
    const float left = oval ? of[0] - reach : band ? least(least(at[0], at[2]), least(at[4], at[6])) - out : stand->body[0];
    const float right = oval ? of[0] + reach : band ? most(most(at[0], at[2]), most(at[4], at[6])) + out : stand->body[2];
    const float top = oval ? of[1] - reach : band ? least(least(at[1], at[3]), least(at[5], at[7])) - out : stand->body[1];
    const float end = oval ? of[1] + reach : band ? most(most(at[1], at[3]), most(at[5], at[7])) + out : stand->body[3];

    for (int y = (int)most(most(top, stand->body[1]), 0); y < (int)least(end, stand->body[3]) + 1 && y < page.h; y++) {
        for (int x = (int)most(most(left, stand->body[0]), 0); x < (int)least(right, stand->body[2]) + 1 && x < page.w; x++) {
            const float px = (float)x + 0.5F, py = (float)y + 0.5F;
            float strong = 0, edge;

            if (oval) {
                const float dx = px - of[0], dy = py - of[1], a = (dx * c + dy * s) / of[2], b = (dy * c - dx * s) / of[3];

                strong = a * a + b * b < 1 ? (1 - a * a - b * b) * (1 - a * a - b * b) * of[4] / 100 : 0;
            } else if (part->kind == PART_BAND) {
                const float away = four_away(px, py, stand->window), wide = soft((away - of[0]) / of[1]);

                if (away > 0 && wide > 0) {
                    /* which side of the window it is on: the edge's slope there */
                    const float sx = (four_away(px + 1, py, stand->window) - away), sy = (four_away(px, py + 1, stand->window) - away);

                    strong = wide * ((sy < 0 ? of[2] : of[3]) * sy * sy + (sx < 0 ? of[4] : of[5]) * sx * sx) / 100;
                }
            } else {
                strong = stand->map[y * page.w + x] > -of[0] ? soft(stand->map[y * page.w + x] / of[0]) * of[1] / 100 : 0;
            }
            if (strong > 0.002F && (edge = part_of(0.5F - stand->map[y * page.w + x])) > 0) {
                tint(page, x, y, part->color, strong * edge);
            }
        }
    }
}

/* for along_curve: a body's distances and its color, and a shape on it */
struct painted {
    struct canvas page;
    float *map;
    uint32_t color;
    float in;
};
static void paint_body(void *with, int x, int y, float away)
{
    const struct painted *to = with;

    to->map[y * to->page.w + x] = away;
    tint(to->page, x, y, to->color, part_of(0.5F - away));
}

static void paint_shape(void *with, int x, int y, float away)
{
    const struct painted *to = with;

    tint(to->page, x, y, to->color, part_of(0.5F - to->in - away) * part_of(0.5F - to->map[y * to->page.w + x]));
}

static void draw_part(struct canvas page, const struct part *part, struct stand *stand)
{
    struct painted painted = {page, stand->map, part->color, part->of[0]};
    const float *on = stand->map;
    float of[9];

    for (int i = 0; i < 9; i++) {
        of[i] = part->of[i];
    }
    switch (part->kind) {
    case PART_BODY:
        memcpy(stand->body, of, sizeof of);
        if (part->outline) {
            along_curve(page.w, page.h, part->outline, stand->reach, 0, paint_body, &painted);
            break;
        }
        for (int by = 0; by < page.h; by += BLOCK) {
            for (int bx = 0; bx < page.w; bx += BLOCK) {
                const float middle = body_away((float)bx + BLOCK / 2.0F, (float)by + BLOCK / 2.0F, of);
                /* its bow leans the edge, so that the way there is a little longer than it is told */
                const int side = block_side(middle, stand->reach * 1.5F + 8);

                for (int y = by; y < by + BLOCK && y < page.h; y++) {
                    for (int x = bx; x < bx + BLOCK && x < page.w; x++) {
                        paint_body(&painted, x, y, side ? middle : body_away((float)x + 0.5F, (float)y + 0.5F, of));
                    }
                }
            }
        }
        break;
    case PART_SHAPE:
        along_curve(page.w, page.h, part->outline, painted.in + 1, 1, paint_shape, &painted);
        break;
    case PART_BOX:
        fill(page, of[0], of[1], of[2], of[3], part->color, box_away, of, on);
        break;
    case PART_ROUND:
        fill(page, of[0] - of[2], of[1] - of[2], of[0] + of[2], of[1] + of[2], part->color, round_away, of, on);
        break;
    case PART_PILL:
        fill(page, least(of[0], of[2]) - of[4], least(of[1], of[3]) - of[4], most(of[0], of[2]) + of[4],
             most(of[1], of[3]) + of[4], part->color, pill_away, of, on);
        break;
    case PART_WINDOW:
        memcpy(stand->window, of, sizeof of);
        /* fall through */
    case PART_FOUR:
        fill(page, least(least(of[0], of[2]), least(of[4], of[6])) - of[8], least(least(of[1], of[3]), least(of[5], of[7])) - of[8],
             most(most(of[0], of[2]), most(of[4], of[6])) + of[8], most(most(of[1], of[3]), most(of[5], of[7])) + of[8],
             part->color, four_away, of, on);
        break;
    case PART_LIGHT:
    case PART_BAND:
    case PART_RIM:
        draw_light(page, part, of, stand);
        break;
    case PART_DOTS:
        for (int i = 0; i < part->of[2] * part->of[3]; i++) {
            const float x = of[0] + (float)(i % part->of[2]) * of[4], y = of[1] + (float)(i / part->of[2]) * of[4], r = of[5];

            fill(page, x - r, y - r + 1, x + r, y + r + 1, RGB(0x6a, 0x6b, 0x74), round_away, (const float[]){x + 0.7F, y + 1, r}, on);
            fill(page, x - r, y - r, x + r, y + r, part->color, round_away, (const float[]){x, y, r}, on);
        }
        break;
    case PART_WORDS:
        print(page, part->of[0], part->of[1], part->words, part->of[2], part->of[3], part->color);
        break;
    }
}

/* soft plastic, lit from above: a shape's shadow under it, and light over it that goes from its top to its foot */
static void shadow(struct canvas page, float left, float top, float right, float end, shape *away, const float *of)
{
    for (int y = (int)top - 4; y < (int)end + 14 && y < page.h; y++) {
        for (int x = (int)left - 8; x < (int)right + 9 && x < page.w; x++) {
            if (x >= 0 && y >= 0) {
                tint(page, x, y, BLACK, soft(most(away((float)x + 0.5F, (float)y - 4.5F, of) + 2, 0) / 10) * 0.4F);
            }
        }
    }
}

static void light_over(struct canvas page, float left, float top, float right, float end, shape *away, const float *of)
{
    for (int y = (int)top; y < (int)end + 1 && y < page.h; y++) {
        const float down = ((float)y - top) / (end - top);

        for (int x = (int)left; x < (int)right + 1 && x < page.w; x++) {
            const float in = part_of(0.5F - away((float)x + 0.5F, (float)y + 0.5F, of));

            if (x >= 0 && y >= 0 && in > 0) {
                tint(page, x, y, down < 0.5F ? RGB(0xff, 0xff, 0xff) : BLACK, in * fabsf(down - 0.5F) * (down < 0.5F ? 0.5F : 0.3F));
            }
        }
    }
}

static float cross_away(float x, float y, const float *of)
{
    const float a = box_away(x, y, (const float[]){of[0] - of[3], of[1] - of[2], of[0] + of[3], of[1] + of[2], 10});
    const float b = box_away(x, y, (const float[]){of[0] - of[2], of[1] - of[3], of[0] + of[2], of[1] + of[3], 10});

    return a < b ? a : b;
}

static void draw_pad(struct canvas page, const struct skin *skin)
{
    static const int ways[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    const float x = skin->pad.x, y = skin->pad.y, r = skin->pad.r, arm = skin->pad.arm, room = r + 4;

    if (!skin->pad.color) {
        return; /* its parts have it whole */
    }
    shadow(page, x - room, y - room, x + room, y + room, cross_away, (const float[]){x, y, r, arm});
    fill(page, x - room, y - room, x + room, y + room, skin->pad.edge, cross_away, (const float[]){x, y, r + 3, arm + 3}, NULL);
    fill(page, x - room, y - room, x + room, y + room, skin->pad.color, cross_away, (const float[]){x, y, r, arm}, NULL);
    light_over(page, x - r, y - r, x + r, y + r, cross_away, (const float[]){x, y, r, arm});
    if (!skin->pad.arrows) {
        shadow(page, x - 9, y - 12, x + 9, y + 6, round_away, (const float[]){x, y - 4, 7}); /* the dent in its middle */
        return;
    }
    for (int i = 0; i < 4; i++) {
        const float dx = (float)ways[i][0], dy = (float)ways[i][1], tip = r - 10, foot = r - 24;

        /* the corners go round clockwise */
        fill(page, x - r, y - r, x + r, y + r, skin->pad.arrows, three_away,
             (const float[]){x + dx * tip, y + dy * tip, x + dx * foot - dy * 14, y + dy * foot + dx * 14,
                             x + dx * foot + dy * 14, y + dy * foot - dx * 14, 0}, NULL);
    }
}

/* a shiny button's light: a bright line along its upper edge, and a window's reflection low on the right */
static void shine(struct canvas page, float bx, float by, float r)
{
    for (int y = (int)(by - r); y < (int)(by + r) + 1; y++) {
        for (int x = (int)(bx - r); x < (int)(bx + r) + 1; x++) {
            const float dx = ((float)x + 0.5F - bx) / r, dy = ((float)y + 0.5F - by) / r, away = sqrtf(dx * dx + dy * dy);

            if (away < 1 && x >= 0 && x < page.w && y >= 0 && y < page.h) {
                const float line = soft((away - 0.84F) / 0.1F) * part_of(-dy * 0.9F - dx * 0.35F) * 0.85F;
                const float round_low = soft((away - 0.8F) / 0.35F) * part_of(dy) * 0.16F;
                const float window = part_of((0.24F - fabsf(dx - 0.2F - (dy - 0.5F) * 0.25F)) * r / 2) *
                                     part_of((0.2F - fabsf(dy - 0.52F)) * r / 2) * 0.72F;

                tint(page, x, y, RGB(0xff, 0xff, 0xff), most(most(line, round_low), window));
            }
        }
    }
}

static void draw_button(struct canvas page, const struct skin *skin, const struct skin_button *b)
{
    const uint32_t color = b->color, edge = b->edge;
    /* a slanted one rises to the right by 4 in 9 */
    const float dx = (float)b->pill * 0.9F, dy = (float)b->pill * 0.4F, x = b->x, y = b->y, r = b->r;

    if (!skin->glossy) {
        shadow(page, x - dx - r, y - dy - r, x + dx + r, y + dy + r, pill_away, (const float[]){x - dx - 0.1F, y + dy, x + dx + 0.1F, y - dy, r});
    }
    for (float e = 0; e <= 3; e += 3) {
        const uint32_t with = e > 0 ? color : edge;

        if (b->pill) {
            fill(page, x - dx - r, y - dy - r, x + dx + r, y + dy + r, with, pill_away,
                 (const float[]){x - dx, y + dy, x + dx, y - dy, r - e}, NULL);
        } else {
            fill(page, x - r, y - r, x + r, y + r, with, round_away, (const float[]){x, y, r - e}, NULL);
        }
    }
    if (!skin->glossy) {
        light_over(page, x - dx - r, y - dy - r, x + dx + r, y + dy + r, pill_away,
                   (const float[]){x - dx - 0.1F, y + dy, x + dx + 0.1F, y - dy, r - 3});
    } else if (!b->pill) {
        shine(page, x, y, r - 3);
    }
    if (b->print_x || b->print_y) {
        print(page, b->x + b->print_x, b->y + b->print_y, b->print, strlen(b->print) == 1, 0, skin->print);
    } else {
        print(page, b->x, b->y + (int)dy + b->r + 4, b->print, strlen(b->print) == 1, 0, skin->print);
    }
}

static void draw_body(struct canvas page, const struct skin *skin)
{
    struct stand stand = {{0}, {0}, malloc((size_t)page.w * (size_t)page.h * sizeof(float)), 1};

    if (!stand.map) {
        return; /* the screen and the words are there all the same */
    }
    for (int i = 0; i < skin->parts; i++) {
        if (skin->part[i].kind == PART_RIM) {
            stand.reach = most(stand.reach, skin->part[i].of[0]);
        }
    }
    for (int i = 0; i < skin->parts; i++) {
        draw_part(page, &skin->part[i], &stand);
        page_percent = 5 + 80 * (i + 1) / skin->parts;
    }
    draw_pad(page, skin);
    for (int i = 0; i < SKIN_BUTTONS; i++) {
        draw_button(page, skin, &skin->button[i]);
    }
    free(stand.map);
}

static void box(struct canvas page, int left, int top, int right, int end, int radius, uint32_t color)
{
    fill(page, (float)left, (float)top, (float)right, (float)end, color, box_away,
         (const float[]){(float)left, (float)top, (float)right, (float)end, (float)radius}, NULL);
}

/* a small Vita, lying or standing, lit where it is the way in use */
static void little_vita(struct canvas page, int y, int standing, int lit)
{
    const int w = standing ? 17 : 33, h = standing ? 33 : 17;
    const int in_x = standing ? 3 : 10, in_y = standing ? 10 : 3;

    box(page, TURN_X - w, y - h, TURN_X + w, y + h, 9, lit ? RGB(0x1a, 0x8a, 0xe0) : RGB(0x78, 0x7e, 0x8a));
    box(page, TURN_X - w + in_x, y - h + in_y, TURN_X + w - in_x, y + h - in_y, 2, PLAIN);
}

/* what is wrong with a skin, in lines of whole words, on a dark red ground */
static void tell(struct canvas page, struct page_kind kind)
{
    static uint8_t cover[HUD_PAGE_H][HUD_PAGE_W];
    const int left = 16, right = page.w - 16, first = kind.upright ? 700 : 5;
    int x = left, y = first;

    box(page, 0, first - 5, page.w, first + (kind.upright ? 110 : 20), 0, RGB(0x78, 0x18, 0x20));
    for (const char *from = kind.trouble; *from;) {
        const size_t length = strcspn(from, " ");
        char word[40];
        int wide;

        snprintf(word, sizeof word, "%.*s", (int)length, from);
        wide = hud_text_width(0, word);
        wide = wide < HUD_PAGE_W ? wide : HUD_PAGE_W;
        if (x + wide > right && x > left) {
            x = left;
            y += 19;
        }
        if (y > first + 100) {
            return;
        }
        hud_text_cover(0, word, cover);
        for (int j = 0; j < 18; j++) {
            for (int i = 0; i < wide && x + i < page.w; i++) {
                tint(page, x + i, y + j, RGB(0xff, 0xff, 0xff), (float)cover[j][(HUD_PAGE_W - wide) / 2 + i] / 255);
            }
        }
        x += wide + 4;
        from += length + strspn(from + length, " ");
    }
}

void page_draw(struct page_kind kind, uint32_t *to)
{
    const struct canvas page = {to, width_of(kind), height_of(kind)};
    const struct page_screen at = page_screen(kind);
    const struct skin *body = kind.skin;
    const int columns = columns_of(kind), side = kind.upright ? 0 : HINT_SIDE, wide = (page.w - 2 * side) / columns;

    page_percent = 0;
    for (int i = 0; i < page.w * page.h; i++) {
        to[i] = body ? BLACK : PLAIN;
    }
    page_percent = 5;
    if (body) {
        draw_body(page, body);
    } else {
        box(page, at.x - 14, at.y - 14, at.x + VMU_W * at.zoom + 14, at.y + VMU_H * at.zoom + 14, 1, FRAME);
        if (!kind.upright) {
            little_vita(page, TURN_LYING, 0, 1);
            little_vita(page, TURN_STANDING, 1, 0);
        }
    }
    if (body && !kind.upright) { /* the hints lie on the body's chin, in a dark glass bar */
        const float bar[5] = {HINT_SIDE - 6, 466, PAGE_LONG - HINT_SIDE + 6, 518, 16};

        for (int y = (int)bar[1]; y < (int)bar[3] + 1; y++) {
            for (int x = (int)bar[0]; x < (int)bar[2] + 1; x++) {
                tint(page, x, y, BLACK, part_of(0.5F - box_away((float)x + 0.5F, (float)y + 0.5F, bar)) * 0.66F);
            }
        }
    }
    for (int i = 0; i < HINTS; i++) {
        const struct hint *hint = &hints[kind.upright != 0][i];

        lay_words(page, side + wide / 2 + i % columns * wide, hint_top(kind) + i / columns * HINT_ROW, tr(hint->button),
                  tr(hint->does));
    }
    if (!body && kind.trouble) {
        tell(page, kind);
    }
    page_percent = 100;
}

int page_spot(struct page_kind kind, int i, struct page_spot *out)
{
    static const struct {
        int x, y;
        unsigned button;
    } ways[4] = {{0, -1, VMU_BTN_UP}, {0, 1, VMU_BTN_DOWN}, {-1, 0, VMU_BTN_LEFT}, {1, 0, VMU_BTN_RIGHT}};
    const struct skin *body = kind.skin;

    if (!body) {
        return 0;
    }
    if (i < 4) {
        const int out_there = body->pad.r - body->pad.arm;

        *out = (struct page_spot){body->pad.x + ways[i].x * out_there, body->pad.y + ways[i].y * out_there,
                                  body->pad.arm + 3, ways[i].button};
        return 1;
    }
    if (i - 4 < SKIN_BUTTONS) {
        const struct skin_button *b = &body->button[i - 4];

        *out = (struct page_spot){b->x, b->y, b->pill ? b->pill : b->r, b->button};
        return 1;
    }
    return 0;
}

unsigned page_touched(struct page_kind kind, int x, int y)
{
    const struct skin *body = kind.skin;
    struct page_spot spot;

    if (x < 0 || y < 0 || x >= width_of(kind) || y >= height_of(kind)) {
        return 0;
    }
    if (y >= hint_top(kind) - 8) {
        const int columns = columns_of(kind), side = kind.upright ? 0 : HINT_SIDE;
        const int row = (y - hint_top(kind) + 8) / HINT_ROW, column = (x - side) * columns / (width_of(kind) - 2 * side);
        const int i = row * columns + column;

        if (x < side || column >= columns || i >= HINTS) {
            return 0;
        }
        /* the skins' hint is for two buttons, and each has its half */
        if (hints[kind.upright != 0][i].touched == PAGE_SKIN && (x - side) * columns * 2 / (width_of(kind) - 2 * side) % 2 == 0) {
            return PAGE_SKIN_BACK;
        }
        return hints[kind.upright != 0][i].touched;
    }
    if (!body) {
        return !kind.upright && x > TURN_X - 62 && y > TURN_STANDING - 46 && y < TURN_STANDING + 46 ? PAGE_TURN : 0;
    }
    for (int i = 4; page_spot(kind, i, &spot); i++) {
        const int dx = x - spot.x, dy = y - spot.y, r = spot.r + FINGER;

        if (dx * dx + dy * dy < r * r) {
            return spot.button;
        }
    }
    {
        const int dx = x - body->pad.x, dy = y - body->pad.y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        const int far = body->pad.r + FINGER;

        if (dx * dx + dy * dy >= far * far || (ax < 14 && ay < 14)) {
            return 0;
        }
        /* one way at a time, as the minigame takes them */
        return ax > ay ? (dx < 0 ? VMU_BTN_LEFT : VMU_BTN_RIGHT) : (dy < 0 ? VMU_BTN_UP : VMU_BTN_DOWN);
    }
}

void page_turn_stick(int *x, int *y)
{
    const int was = *x;

    *x = -*y;
    *y = was;
}

void page_turn_touch(int *x, int *y)
{
    const int was = *x;

    *x = PAGE_SHORT - 1 - *y;
    *y = was;
}
