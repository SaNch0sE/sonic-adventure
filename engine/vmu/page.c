/* see page.h. the body follows the shape of a VMU, drawn from nothing but the numbers here */
#include "page.h"

#include <string.h>

#include "../sa1/hud_page.h"
#include "../sa1/vmu.h"
#include "../sa1/words.h"
#include "skins.h"
#include "vmu_core.h"

#define BLACK RGB(0, 0, 0)
#define PLAIN RGB(0x24, 0x28, 0x30)
#define FRAME RGB(0xe8, 0xea, 0xee)
#define FINGER 14 /* a finger is this much wider than what it means */

struct canvas {
    uint32_t *at;
    int w, h;
};

/* the hints: two rows of four upright, and one of eight sideways */
#define HINTS 8
#define HINT_ROW 78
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
     {"R", TR("Skin"), PAGE_SKIN}},
    {{TR("Right stick"), TR("Move"), 0},
     {TR("Circle"), "A", 0},
     {TR("Triangle"), "B", 0},
     {TR("Cross"), TR("Colors"), PAGE_COLORS},
     {TR("Start"), TR("Close"), VMU_BTN_MODE},
     {TR("Select"), TR("Sleep"), VMU_BTN_SLEEP},
     {TR("Square"), TR("Turn"), PAGE_TURN},
     {"R", TR("Skin"), PAGE_SKIN}}};

/* the choice of the two ways to hold the Vita, beside the plain sideways screen: a Vita lying and one standing */
#define TURN_X 883
#define TURN_LYING 190
#define TURN_STANDING 282

static const struct skin *body_of(struct page_kind kind)
{
    return skin_of(kind.upright, kind.skin);
}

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
    return !kind.upright ? 484 : body_of(kind) ? 796 : 520;
}

int page_next_skin(struct page_kind kind)
{
    for (int next = kind.skin + 1; next < VMU_SKINS; next++) {
        if (skin_of(kind.upright, next)) {
            return next;
        }
    }
    return VMU_SKIN_OFF;
}

struct page_screen page_screen(struct page_kind kind)
{
    const struct skin *body = body_of(kind);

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

/* a shape: 1 where the point is in it. points are in quarters of a pixel, so that an edge is smooth */
typedef int shape(int x, int y, const int *of);

static void fill(struct canvas page, int left, int top, int right, int end, uint32_t color, shape *in,
                 const int *of)
{
    for (int y = top < 0 ? 0 : top; y < end && y < page.h; y++) {
        for (int x = left < 0 ? 0 : left; x < right && x < page.w; x++) {
            int hits = 0;

            for (int k = 0; k < 16; k++) {
                hits += in(x * 4 + k % 4, y * 4 + k / 4, of);
            }
            if (hits) {
                uint32_t *at = &page.at[y * page.w + x];

                *at = mix(*at, color, (unsigned)hits * 255 / 16);
            }
        }
    }
}

static int in_round(int x, int y, const int *of)
{
    const int dx = x - of[0] * 4, dy = y - of[1] * 4, r = of[2] * 4;

    return dx * dx + dy * dy < r * r;
}

/* left, top, right, end, and the corners' radius */
static int in_box(int x, int y, const int *of)
{
    const int left = of[0] * 4, top = of[1] * 4, right = of[2] * 4, end = of[3] * 4, r = of[4] * 4;
    int dx = 0, dy = 0;

    if (x < left || y < top || x >= right || y >= end) {
        return 0;
    }
    dx = x < left + r ? left + r - x : x >= right - r ? x - (right - r) : 0;
    dy = y < top + r ? top + r - y : y >= end - r ? y - (end - r) : 0;
    return dx * dx + dy * dy < r * r || !dx || !dy;
}

/* PART_BODY's */
static int in_body(int x, int y, const int *of)
{
    const int left = of[0] * 4, right = of[2] * 4, middle = (left + right) / 2, half = middle - left;
    const long long dx = x - middle;
    const int bow = (int)(dx * dx * of[7] * 4 / ((long long)half * half));
    const int high = y < (of[1] + of[3]) * 2;
    int at = high ? y - bow : y + bow, r, side, up;

    if (x < left || x >= right || at < of[1] * 4 || at >= of[3] * 4) {
        return 0;
    }
    r = (high ? of[4] : x < middle ? of[5] : of[6]) * 4;
    side = x < middle ? left + r - x : x - (right - r);
    up = high ? of[1] * 4 + r - at : at - (of[3] * 4 - r);
    return side <= 0 || up <= 0 || side * side + up * up < r * r;
}

/* PART_PILL's */
static int in_pill(int x, int y, const int *of)
{
    const long long ax = of[0] * 4, ay = of[1] * 4, bx = of[2] * 4, by = of[3] * 4, r = of[4] * 4;
    const long long lx = bx - ax, ly = by - ay, long2 = lx * lx + ly * ly;
    long long t = (x - ax) * lx + (y - ay) * ly, dx, dy;

    t = t < 0 ? 0 : t > long2 ? long2 : t;
    dx = (x - ax) * long2 - lx * t; /* each times the length's square, so that nothing is rounded */
    dy = (y - ay) * long2 - ly * t;
    return dx / long2 * (dx / long2) + dy / long2 * (dy / long2) < r * r;
}

/* a triangle whose tip is of[0], of[1], of[2] long, toward of[3], of[4] */
static int in_arrow(int x, int y, const int *of)
{
    const int dx = of[0] * 4 - x, dy = of[1] * 4 - y;
    const int along = dx * of[3] + dy * of[4], across = dx * of[4] + dy * of[3];

    return along >= 0 && along < of[2] * 4 && across <= along && -across <= along;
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

/* a word as printed on the body: its letters alone, without the edge that hints have */
static void print(struct canvas page, int middle, int top, const char *word, uint32_t color)
{
    static uint8_t cover[HUD_PAGE_H][HUD_PAGE_W];

    hud_text_cover(strlen(word) == 1, word, cover);
    for (int y = 0; y < 26; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            const int px = middle - HUD_PAGE_W / 2 + x;

            if (px >= 0 && px < page.w && top + y < page.h) {
                uint32_t *at = &page.at[(top + y) * page.w + px];

                *at = mix(*at, color, cover[y][x]);
            }
        }
    }
}

static int least(int a, int b)
{
    return a < b ? a : b;
}

static int most(int a, int b)
{
    return a > b ? a : b;
}

static void draw_part(struct canvas page, const struct part *part, const struct part *body)
{
    int of[8];

    for (int i = 0; i < 8; i++) {
        of[i] = part->of[i];
    }
    switch (part->kind) {
    case PART_END:
        break;
    case PART_BODY:
        fill(page, of[0], of[1] - 1, of[2], of[3] + 1, part->color, in_body, of);
        break;
    case PART_BOX:
        of[0] = most(of[0], body->of[0]);
        of[2] = least(of[2], body->of[2]);
        of[3] = least(of[3], body->of[3] - body->of[7]);
        fill(page, of[0], of[1], of[2], of[3], part->color, in_box, of);
        break;
    case PART_ROUND:
        fill(page, of[0] - of[2], of[1] - of[2], of[0] + of[2], of[1] + of[2], part->color, in_round, of);
        break;
    case PART_PILL:
        fill(page, least(of[0], of[2]) - of[4], least(of[1], of[3]) - of[4], most(of[0], of[2]) + of[4],
             most(of[1], of[3]) + of[4], part->color, in_pill, of);
        break;
    }
}

static void draw_pad(struct canvas page, const struct skin *skin)
{
    static const int ways[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    const int x = skin->pad.x, y = skin->pad.y, r = skin->pad.r, arm = skin->pad.arm, room = r + 4;

    for (int e = 3; e >= 0; e -= 3) {
        const uint32_t color = e ? skin->pad.edge : skin->pad.color;

        fill(page, x - room, y - room, x + room, y + room, color, in_box,
             (const int[]){x - arm - e, y - r - e, x + arm + e, y + r + e, 10});
        fill(page, x - room, y - room, x + room, y + room, color, in_box,
             (const int[]){x - r - e, y - arm - e, x + r + e, y + arm + e, 10});
    }
    fill(page, x - arm, y - arm, x + arm, y + arm, skin->pad.color, in_round, (const int[]){x, y, arm * 2});
    for (int i = 0; i < 4; i++) {
        fill(page, x - r, y - r, x + r, y + r, skin->pad.arrows, in_arrow,
             (const int[]){x + ways[i][0] * (r - 10), y + ways[i][1] * (r - 10), 14, ways[i][0], ways[i][1]});
    }
}

static void draw_button(struct canvas page, const struct skin *skin, const struct skin_button *b)
{
    const int big = b->button == VMU_BTN_A || b->button == VMU_BTN_B;
    const uint32_t color = big ? skin->big.color : skin->small.color, edge = big ? skin->big.edge : skin->small.edge;
    /* a slanted one rises to the right by 4 in 9 */
    const int dx = b->pill * 9 / 10, dy = b->pill * 4 / 10;

    for (int e = 0; e <= 3; e += 3) {
        const struct part part = {PART_PILL, e ? color : edge, {(int16_t)(b->x - dx), (int16_t)(b->y + dy),
                                  (int16_t)(b->x + dx), (int16_t)(b->y - dy), (int16_t)(b->r - e)}};
        const struct part round = {PART_ROUND, part.color, {b->x, b->y, (int16_t)(b->r - e)}};

        draw_part(page, b->pill ? &part : &round, NULL);
    }
    print(page, b->x, b->y + dy + b->r + 4, b->print, skin->print);
}

static void draw_body(struct canvas page, const struct skin *skin)
{
    const struct part *body = NULL;

    for (const struct part *part = skin->parts; part->kind != PART_END; part++) {
        body = part->kind == PART_BODY ? part : body;
        draw_part(page, part, body);
    }
    draw_pad(page, skin);
    for (const struct skin_button *b = skin->buttons; b->button; b++) {
        draw_button(page, skin, b);
    }
}

static void box(struct canvas page, int left, int top, int right, int end, int radius, uint32_t color)
{
    fill(page, left, top, right, end, color, in_box, (const int[]){left, top, right, end, radius});
}

/* a small Vita, lying or standing, lit where it is the way in use */
static void little_vita(struct canvas page, int y, int standing, int lit)
{
    const int w = standing ? 17 : 33, h = standing ? 33 : 17;
    const int in_x = standing ? 3 : 10, in_y = standing ? 10 : 3;

    box(page, TURN_X - w, y - h, TURN_X + w, y + h, 9, lit ? RGB(0x1a, 0x8a, 0xe0) : RGB(0x78, 0x7e, 0x8a));
    box(page, TURN_X - w + in_x, y - h + in_y, TURN_X + w - in_x, y + h - in_y, 2, PLAIN);
}

void page_draw(struct page_kind kind, uint32_t *to)
{
    const struct canvas page = {to, width_of(kind), height_of(kind)};
    const struct page_screen at = page_screen(kind);
    const struct skin *body = body_of(kind);
    const int columns = columns_of(kind), wide = page.w / columns;

    for (int i = 0; i < page.w * page.h; i++) {
        to[i] = body ? BLACK : PLAIN;
    }
    if (body) {
        draw_body(page, body);
    } else {
        box(page, at.x - 14, at.y - 14, at.x + VMU_W * at.zoom + 14, at.y + VMU_H * at.zoom + 14, 1, FRAME);
        if (!kind.upright) {
            little_vita(page, TURN_LYING, 0, 1);
            little_vita(page, TURN_STANDING, 1, 0);
        }
    }
    for (int i = 0; i < HINTS; i++) {
        const struct hint *hint = &hints[kind.upright != 0][i];

        lay_words(page, wide / 2 + i % columns * wide, hint_top(kind) + i / columns * HINT_ROW, tr(hint->button),
                  tr(hint->does));
    }
}

int page_spot(struct page_kind kind, int i, struct page_spot *out)
{
    static const struct {
        int x, y;
        unsigned button;
    } ways[4] = {{0, -1, VMU_BTN_UP}, {0, 1, VMU_BTN_DOWN}, {-1, 0, VMU_BTN_LEFT}, {1, 0, VMU_BTN_RIGHT}};
    const struct skin *body = body_of(kind);

    if (!body) {
        return 0;
    }
    if (i < 4) {
        const int out_there = body->pad.r - body->pad.arm;

        *out = (struct page_spot){body->pad.x + ways[i].x * out_there, body->pad.y + ways[i].y * out_there,
                                  body->pad.arm + 3, ways[i].button};
        return 1;
    }
    if (i - 4 < (int)(sizeof body->buttons / sizeof *body->buttons) && body->buttons[i - 4].button) {
        const struct skin_button *b = &body->buttons[i - 4];

        *out = (struct page_spot){b->x, b->y, b->pill ? b->pill : b->r, b->button};
        return 1;
    }
    return 0;
}

unsigned page_touched(struct page_kind kind, int x, int y)
{
    const struct skin *body = body_of(kind);
    struct page_spot spot;

    if (x < 0 || y < 0 || x >= width_of(kind) || y >= height_of(kind)) {
        return 0;
    }
    if (y >= hint_top(kind) - 8) {
        const int columns = columns_of(kind), i = (y - hint_top(kind) + 8) / HINT_ROW * columns + x / (width_of(kind) / columns);

        return i < HINTS ? hints[kind.upright != 0][i].touched : 0;
    }
    if (!body) {
        return !kind.upright && x > TURN_X - 62 && y > TURN_STANDING - 46 && y < TURN_STANDING + 46 ? PAGE_TURN : 0;
    }
    if (!kind.upright) {
        return 0;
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
