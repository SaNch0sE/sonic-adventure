/* see skins.h. the shapes are drawn after the look of old handhelds, by these numbers alone: no picture, name or mark of
 * anyone's is here */
#include "skins.h"

#include <stddef.h>

#include "../sa1/vmu.h"
#include "vmu_core.h"

#define WHITE RGB(0xff, 0xff, 0xff)
#define NIGHT RGB(0x00, 0x00, 0x00)

/* white with violet buttons, as the memory card itself */
static const struct skin vmu = {
    .screen_x = 56, .screen_y = 158, .zoom = 9,
    .parts = {{PART_BODY, RGB(0xc6, 0xc9, 0xd2), {16, 12, 528, 772, 34, 34, 34, 16}},
              {PART_BODY, RGB(0xf0, 0xf1, 0xf4), {20, 16, 524, 768, 32, 32, 32, 16}},
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {0, 94, 544, 98, 0}}, /* the cap's seam, and the sides' */
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {36, 98, 38, 780, 0}},
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {506, 98, 508, 780, 0}},
              {PART_ROUND, RGB(0xd6, 0xd8, 0xdf), {272, 54, 30}},
              {PART_ROUND, RGB(0xc6, 0xc9, 0xd2), {272, 54, 26}},
              {PART_BOX, RGB(0xc6, 0xc9, 0xd2), {44, 136, 500, 468, 16}}, /* the window */
              {PART_BOX, RGB(0x5c, 0x66, 0x64), {47, 139, 497, 465, 13}},
              {PART_ROUND, RGB(0xd6, 0xd8, 0xdf), {146, 626, 94}}}, /* the pad's dish */
    .pad = {146, 626, 82, 27, RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e), RGB(0x5b, 0x53, 0x88)},
    .print = RGB(0x5a, 0x5e, 0x6c),
    .big = {RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e)},
    .small = {RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e)},
    .buttons = {{312, 664, 42, 0, VMU_BTN_A, "A"},
                {436, 610, 42, 0, VMU_BTN_B, "B"},
                {278, 540, 17, 0, VMU_BTN_MODE, "MODE"},
                {372, 540, 17, 0, VMU_BTN_SLEEP, "SLEEP"}}};

/* a grey brick with a black cross and wine red buttons, a cut lower corner and slots for its sound */
static const struct skin gray = {
    .screen_x = 80, .screen_y = 96, .zoom = 8,
    .parts = {{PART_BODY, RGB(0x9c, 0x9b, 0x98), {16, 10, 528, 774, 18, 18, 96, 0}},
              {PART_BODY, RGB(0xc9, 0xc8, 0xc3), {20, 14, 524, 770, 15, 15, 92, 0}},
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {20, 36, 524, 39, 0}}, /* the grooves of its back */
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {60, 14, 63, 36, 0}},
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {481, 14, 484, 36, 0}},
              {PART_BOX, RGB(0x5f, 0x60, 0x72), {44, 56, 500, 384, 22}}, /* the window, with its two lines and a light */
              {PART_BOX, RGB(0x8c, 0x24, 0x4c), {66, 70, 478, 73, 0}},
              {PART_BOX, RGB(0x2c, 0x2f, 0x7a), {66, 78, 478, 81, 0}},
              {PART_ROUND, RGB(0xd8, 0x2a, 0x3a), {62, 190, 6}},
              {PART_ROUND, RGB(0xbc, 0xbb, 0xb6), {138, 560, 98}},
              {PART_PILL, RGB(0xbc, 0xbb, 0xb6), {318, 608, 442, 550, 54}}, /* the bed of the two buttons */
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {352, 752, 378, 706, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {378, 752, 404, 706, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {404, 752, 430, 706, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {430, 745, 453, 706, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {456, 734, 473, 706, 5}}},
    .pad = {138, 560, 80, 27, RGB(0x2b, 0x2b, 0x30), RGB(0x17, 0x17, 0x1b), RGB(0x4a, 0x4a, 0x52)},
    .print = RGB(0x3c, 0x3e, 0x7c),
    .big = {RGB(0xa1, 0x2a, 0x55), RGB(0x78, 0x1b, 0x3d)},
    .small = {RGB(0x8a, 0x89, 0x8c), RGB(0x70, 0x6f, 0x73)},
    .buttons = {{318, 608, 42, 0, VMU_BTN_A, "A"},
                {442, 550, 42, 0, VMU_BTN_B, "B"},
                {148, 706, 9, 26, VMU_BTN_MODE, "MODE"},
                {248, 706, 9, 26, VMU_BTN_SLEEP, "SLEEP"}}};

/* indigo with a raised middle, pale caps around its shoulders and its lower corners, and a smoky glass */
#define VIOLET RGB(0x57, 0x43, 0xa6)
#define VIOLET_EDGE RGB(0x35, 0x27, 0x70)
#define VIOLET_LOW RGB(0x45, 0x34, 0x8a)
#define VIOLET_LIT RGB(0x9a, 0x88, 0xe4)
#define PALE RGB(0xd6, 0xd6, 0xd4)
#define PALE_EDGE RGB(0x8e, 0x8e, 0x90)
#define SMOKE RGB(0x2b, 0x2d, 0x2f)
#define SMOKE_EDGE RGB(0x12, 0x13, 0x14)
#define SILVER RGB(0xd8, 0xd8, 0xda)

/* upright: the caps and all, the indigo shell on them, and the glass */
static const struct outline violet_all = {20, 16, {{150, 28}, {394, 28}, {430, 40}, {486, 44}, {508, 74}, {512, 180}, {510, 420},
    {512, 640}, {506, 704}, {470, 740}, {400, 750}, {272, 758}, {144, 750}, {74, 740}, {38, 704}, {32, 640}, {34, 420}, {32, 180},
    {36, 74}, {58, 44}}};
static const struct outline violet_shell = {20, 14, {{152, 28}, {392, 28}, {424, 42}, {458, 52}, {486, 86}, {498, 180}, {500, 420},
    {498, 620}, {484, 690}, {452, 728}, {398, 746}, {272, 754}, {146, 746}, {92, 728}, {60, 690}, {46, 620}, {44, 420}, {46, 180},
    {58, 86}, {86, 52}}};
static const struct outline violet_glass = {11, 26, {{84, 100}, {460, 100}, {472, 112}, {474, 380}, {462, 408}, {380, 420}, {272, 424},
    {164, 420}, {82, 408}, {70, 380}, {72, 112}}};
static const struct skin violet = {
    .screen_x = 80, .screen_y = 104, .zoom = 8,
    .parts = {{PART_BODY, PALE, {14, 10, 530, 776}, NULL, &violet_all},
              {PART_RIM, RGB(0x60, 0x60, 0x64), {12, 60}},
              {PART_SHAPE, VIOLET_EDGE, {0}, NULL, &violet_shell},
              {PART_SHAPE, VIOLET, {3}, NULL, &violet_shell},
              {PART_LIGHT, VIOLET_LIT, {272, 22, 210, 14, 80, 0}}, /* light on its upper edge and its flanks */
              {PART_LIGHT, VIOLET_LIT, {70, 470, 60, 150, 26, 8}},
              {PART_LIGHT, NIGHT, {272, 772, 300, 74, 42, 0}},
              {PART_LIGHT, NIGHT, {512, 560, 60, 240, 26, 0}},
              {PART_PILL, VIOLET_LOW, {244, 44, 300, 44, 12}}, /* the oval of its maker, here a Chao's */
              {PART_PILL, VIOLET, {244, 44, 300, 44, 10}},
              {PART_WORDS, VIOLET_LIT, {272, 34, 0, 0}, "CHAO"},
              {PART_SHAPE, SMOKE_EDGE, {0}, NULL, &violet_glass},
              {PART_SHAPE, SMOKE, {4}, NULL, &violet_glass},
              {PART_LIGHT, RGB(0x80, 0x84, 0x88), {120, 92, 150, 20, 45, -4}}, /* what the glass mirrors */
              {PART_WORDS, SILVER, {226, 392, 1, 14}, "CHAO"},
              {PART_WORDS, SILVER, {298, 392, 1, 14}, "ADVANCE"},
              {PART_ROUND, SMOKE_EDGE, {478, 484, 6}},
              {PART_ROUND, RGB(0x6a, 0xe0, 0x70), {478, 484, 4}},
              {PART_WORDS, VIOLET_LIT, {478, 492, 0, 0}, "POWER"},
              {PART_PILL, VIOLET_LOW, {212, 726, 246, 716, 13}}, /* the beds of the two small ones */
              {PART_PILL, VIOLET_LOW, {212, 690, 246, 680, 13}},
              {PART_BOX, VIOLET_EDGE, {372, 690, 452, 695, 2}}, /* the slots of its sound */
              {PART_BOX, VIOLET_EDGE, {370, 702, 450, 707, 2}},
              {PART_BOX, VIOLET_EDGE, {368, 714, 448, 719, 2}},
              {PART_BOX, VIOLET_EDGE, {366, 726, 446, 731, 2}}},
    .pad = {142, 566, 76, 26, PALE, PALE_EDGE, 0},
    .print = VIOLET_LIT,
    .big = {PALE, PALE_EDGE},
    .small = {PALE, PALE_EDGE},
    .buttons = {{324, 604, 40, 0, VMU_BTN_A, "A"},
                {440, 566, 40, 0, VMU_BTN_B, "B"},
                {250, 679, 12, 0, VMU_BTN_MODE, "MODE", -78, 2, 0},
                {250, 715, 12, 0, VMU_BTN_SLEEP, "SLEEP", -78, 2, 0}}};

/* dark satin plastic with a black glass window, shiny black buttons and a blue one */
#define DARK RGB(0x3c, 0x3d, 0x44)
#define DARK_EDGE RGB(0x16, 0x16, 0x1a)
#define SEAM RGB(0x17, 0x17, 0x1b)
#define LIGHT RGB(0xb9, 0xba, 0xc6)
#define GLASS RGB(0x04, 0x04, 0x06)
#define FACET RGB(0x74, 0x75, 0x7e)
#define COAL RGB(0x14, 0x14, 0x18)
#define COAL_EDGE RGB(0x02, 0x02, 0x03)
#define PRINT RGB(0xd4, 0xd5, 0xda)
#define MARK_RED RGB(0xc0, 0x1c, 0x1c)
#define MARK_GREEN RGB(0x10, 0x9a, 0x7a)
#define MARK_BLUE RGB(0x1c, 0x56, 0xc0)
#define BLUE RGB(0x2f, 0x6a, 0xdc)

/* the frame of the screen, whose four sides catch the light, the lower one most. x and y are the screen's */
#define FRAME_OF(x, y, w, h, t) \
    {PART_BOX, RGB(0x5e, 0x5f, 0x68), {(x) - (t) - 3, (y) - (t) - 3, (x) + (w) + (t) + 3, (y) + (h) + (t) + 3, 8}}, \
    {PART_FOUR, RGB(0x6c, 0x6d, 0x77), {(x) - (t), (y) - (t), (x) + (w) + (t), (y) - (t), (x) + (w), (y), (x), (y), 0}}, \
    {PART_FOUR, RGB(0x62, 0x63, 0x6c), {(x) + (w) + (t), (y) - (t), (x) + (w) + (t), (y) + (h) + (t), (x) + (w), (y) + (h), (x) + (w), (y), 0}}, \
    {PART_FOUR, RGB(0xa4, 0xa5, 0xb0), {(x) + (w) + (t), (y) + (h) + (t), (x) - (t), (y) + (h) + (t), (x), (y) + (h), (x) + (w), (y) + (h), 0}}, \
    {PART_FOUR, FACET, {(x) - (t), (y) + (h) + (t), (x) - (t), (y) - (t), (x), (y), (x), (y) + (h), 0}}

/* a round pad of one shiny piece: its four sides are parted by an x, and the lowest one mirrors a window */
#define PAD_OF(x, y, r) \
    {PART_LIGHT, NIGHT, {(x), (y) + 5, (r) + 26, (r) + 26, 85, 0}}, \
    {PART_ROUND, COAL_EDGE, {(x), (y), (r)}}, \
    {PART_ROUND, RGB(0x18, 0x18, 0x1d), {(x), (y), (r) - 4}}, \
    {PART_FOUR, RGB(0x29, 0x29, 0x31), {(x) - 20, (y) - (r) + 15, (x) + 20, (y) - (r) + 15, (x) + 20, (y) - 30, (x) - 20, (y) - 30, 7}}, \
    {PART_FOUR, RGB(0x23, 0x23, 0x2a), {(x) - (r) + 15, (y) - 20, (x) - 30, (y) - 20, (x) - 30, (y) + 20, (x) - (r) + 15, (y) + 20, 7}}, \
    {PART_FOUR, RGB(0x23, 0x23, 0x2a), {(x) + 30, (y) - 20, (x) + (r) - 15, (y) - 20, (x) + (r) - 15, (y) + 20, (x) + 30, (y) + 20, 7}}, \
    {PART_FOUR, RGB(0x3c, 0x3d, 0x47), {(x) - 20, (y) + 30, (x) + 20, (y) + 30, (x) + 20, (y) + (r) - 15, (x) - 20, (y) + (r) - 15, 7}}, \
    {PART_LIGHT, WHITE, {(x), (y) + (r) - 20, 30, 20, 62, 0}}, \
    {PART_LIGHT, WHITE, {(x), (y) - (r) + 11, 34, 5, 34, 0}}, \
    {PART_PILL, COAL_EDGE, {(x) - 26, (y) - 26, (x) + 26, (y) + 26, 1}}, \
    {PART_PILL, COAL_EDGE, {(x) - 26, (y) + 26, (x) + 26, (y) - 26, 1}}, \
    {PART_LIGHT, WHITE, {(x) - (r) * 5 / 8, (y) - (r) * 5 / 8, 20, 6, 48, -45}}, \
    {PART_LIGHT, WHITE, {(x) + (r) * 5 / 8, (y) + (r) * 5 / 8, 14, 6, 42, -45}}, \
    {PART_LIGHT, WHITE, {(x) - (r) * 5 / 8, (y) + (r) * 5 / 8, 14, 6, 42, 45}}

/* upright */
static const struct skin dark = {
    .screen_x = 80, .screen_y = 122, .zoom = 8,
    .glossy = 1,
    .parts = {{PART_BODY, DARK, {16, 12, 528, 772, 54, 78, 78, 8}, NULL},
              {PART_LIGHT, LIGHT, {272, 26, 300, 22, 62, 0}}, /* the light along its top, and in its hollows */
              {PART_LIGHT, NIGHT, {272, 760, 330, 120, 55, 0}},
              {PART_LIGHT, LIGHT, {90, 730, 90, 26, 26, 38}},
              {PART_LIGHT, LIGHT, {446, 722, 110, 22, 30, -40}},
              {PART_WINDOW, SEAM, {76, 84, 468, 84, 446, 400, 98, 400, 44}},
              {PART_BAND, LIGHT, {22, 24, 10, 62, 22, 34}},
              {PART_FOUR, GLASS, {76, 84, 468, 84, 446, 400, 98, 400, 38}},
              FRAME_OF(80, 122, 384, 256, 13),
              {PART_PILL, MARK_RED, {74, 78, 82, 64, 5}},
              {PART_PILL, MARK_GREEN, {92, 78, 100, 64, 5}},
              {PART_PILL, MARK_BLUE, {110, 78, 118, 64, 5}},
              {PART_WORDS, PRINT, {180, 58, 1, 22}, "CHAO GEAR"},
              {PART_WORDS, MARK_GREEN, {412, 54, 0, 0}, "PORTABLE"},
              {PART_WORDS, MARK_GREEN, {412, 70, 0, 0}, "CHAO SYSTEM"},
              {PART_ROUND, RGB(0xe8, 0x3a, 0x3a), {272, 416, 5}},
              {PART_LIGHT, RGB(0xff, 0x50, 0x50), {272, 416, 16, 16, 60, 0}},
              PAD_OF(146, 590, 84),
              {PART_LIGHT, LIGHT, {232, 640, 70, 14, 40, -62}},
              {PART_LIGHT, NIGHT, {322, 646, 62, 62, 75, 0}}, /* the buttons' shadows */
              {PART_LIGHT, NIGHT, {438, 584, 62, 62, 75, 0}},
              {PART_PILL, PRINT, {296, 580, 384, 536, 1}}, /* the line between their names */
              {PART_DOTS, COAL_EDGE, {244, 718, 5, 3, 14, 4}},
              {PART_RIM, NIGHT, {16, 70}}},
    .pad = {146, 590, 78, 25, 0, 0, 0},
    .print = PRINT,
    .big = {COAL, COAL_EDGE},
    .small = {COAL, COAL_EDGE},
    .buttons = {{320, 640, 40, 0, VMU_BTN_A, "A", -36, -66, 0},
                {436, 578, 40, 0, VMU_BTN_B, "B", -40, -60, 0},
                {282, 484, 19, 0, VMU_BTN_MODE, "MODE", 48, -9, BLUE},
                {410, 484, 15, 0, VMU_BTN_SLEEP, "SLEEP", 46, -9, 0}}};

/* and sideways, as such a one was held */
static const struct skin dark_side = {
    .screen_x = 264, .screen_y = 96, .zoom = 9,
    .glossy = 1,
    .parts = {{PART_BODY, DARK, {6, 6, 954, 540, 76, 70, 70, 6}},
              {PART_LIGHT, NIGHT, {480, 540, 560, 60, 60, 0}},
              {PART_LIGHT, LIGHT, {50, 60, 90, 40, 26, -50}}, /* light on its shoulders */
              {PART_LIGHT, LIGHT, {910, 60, 90, 40, 26, 50}},
              {PART_FOUR, RGB(0x2b, 0x2c, 0x32), {142, 2, 818, 2, 806, 62, 154, 62, 0}}, /* the strip over the window */
              {PART_LIGHT, LIGHT, {480, 26, 370, 9, 95, 0}},
              {PART_PILL, SEAM, {140, 6, 154, 68, 1}},
              {PART_PILL, SEAM, {820, 6, 806, 68, 1}},
              {PART_WINDOW, SEAM, {186, 82, 774, 82, 722, 402, 238, 402, 44}},
              {PART_BAND, LIGHT, {24, 25, 0, 66, 34, 34}},
              {PART_FOUR, GLASS, {186, 82, 774, 82, 722, 402, 238, 402, 37}},
              FRAME_OF(264, 96, 432, 288, 14),
              {PART_PILL, MARK_RED, {177, 90, 185, 74, 5}},
              {PART_PILL, MARK_GREEN, {195, 90, 203, 74, 5}},
              {PART_PILL, MARK_BLUE, {213, 90, 221, 74, 5}},
              {PART_WORDS, PRINT, {196, 98, 1, 22}, "CHAO"},
              {PART_WORDS, PRINT, {211, 117, 1, 22}, "GEAR"},
              {PART_ROUND, RGB(0xe8, 0x3a, 0x3a), {214, 158, 5}},
              {PART_LIGHT, RGB(0xff, 0x50, 0x50), {214, 158, 16, 16, 60, 0}},
              {PART_WORDS, PRINT, {215, 167, 0, 0}, "POWER"},
              {PART_WORDS, MARK_GREEN, {757, 98, 0, 0}, "PORTABLE"},
              {PART_WORDS, MARK_GREEN, {742, 114, 0, 0}, "CHAO"},
              {PART_WORDS, MARK_GREEN, {748, 130, 0, 0}, "SYSTEM"},
              PAD_OF(86, 210, 68),
              {PART_LIGHT, LIGHT, {146, 292, 66, 13, 44, -64}}, /* the ridge under the pad's thumb */
              {PART_DOTS, COAL_EDGE, {74, 366, 6, 5, 14, 4}},
              {PART_LIGHT, NIGHT, {824, 312, 54, 54, 75, 0}},
              {PART_LIGHT, NIGHT, {898, 250, 54, 54, 75, 0}},
              {PART_LIGHT, NIGHT, {858, 404, 80, 28, 50, -34}}, /* the hollow for the other hand */
              {PART_LIGHT, LIGHT, {826, 386, 62, 11, 42, -40}},
              {PART_PILL, PRINT, {806, 252, 852, 210, 1}}, /* the line between the buttons' names */
              {PART_RIM, NIGHT, {18, 75}}},
    .pad = {86, 210, 64, 21, 0, 0, 0},
    .print = PRINT,
    .big = {COAL, COAL_EDGE},
    .small = {COAL, COAL_EDGE},
    .buttons = {{822, 306, 33, 0, VMU_BTN_A, "A", -24, -59, 0},
                {896, 244, 33, 0, VMU_BTN_B, "B", -32, -54, 0},
                {842, 106, 19, 0, VMU_BTN_MODE, "MODE", 46, -9, BLUE},
                {842, 156, 13, 0, VMU_BTN_SLEEP, "SLEEP", 44, -9, 0}}};

/* the white one, lying */
static const struct skin vmu_side = {
    .screen_x = 240, .screen_y = 84, .zoom = 10,
    .parts = {{PART_BODY, RGB(0xc6, 0xc9, 0xd2), {6, 8, 954, 538, 44, 44, 44, 7}},
              {PART_BODY, RGB(0xf0, 0xf1, 0xf4), {10, 12, 950, 534, 41, 41, 41, 7}},
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {0, 446, 960, 449, 0}}, /* its seams */
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {208, 0, 210, 446, 0}},
              {PART_BOX, RGB(0xd6, 0xd8, 0xdf), {750, 0, 752, 446, 0}},
              {PART_ROUND, RGB(0xd6, 0xd8, 0xdf), {480, 38, 17}},
              {PART_ROUND, RGB(0xc6, 0xc9, 0xd2), {480, 38, 14}},
              {PART_BOX, RGB(0xc6, 0xc9, 0xd2), {226, 62, 734, 426, 16}}, /* the window */
              {PART_BOX, RGB(0x5c, 0x66, 0x64), {229, 65, 731, 423, 13}},
              {PART_ROUND, RGB(0xd6, 0xd8, 0xdf), {109, 244, 86}}},
    .pad = {109, 244, 74, 25, RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e), RGB(0x5b, 0x53, 0x88)},
    .print = RGB(0x5a, 0x5e, 0x6c),
    .big = {RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e)},
    .small = {RGB(0x8f, 0x86, 0xbd), RGB(0x6f, 0x66, 0x9e)},
    .buttons = {{804, 292, 38, 0, VMU_BTN_A, "A"},
                {898, 236, 38, 0, VMU_BTN_B, "B"},
                {810, 132, 16, 0, VMU_BTN_MODE, "MODE"},
                {892, 132, 16, 0, VMU_BTN_SLEEP, "SLEEP"}}};

/* the grey one, lying */
static const struct skin gray_side = {
    .screen_x = 240, .screen_y = 86, .zoom = 10,
    .parts = {{PART_BODY, RGB(0x9c, 0x9b, 0x98), {6, 8, 954, 538, 18, 18, 64, 0}},
              {PART_BODY, RGB(0xc9, 0xc8, 0xc3), {10, 12, 950, 534, 15, 15, 60, 0}},
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {10, 30, 950, 33, 0}}, /* the grooves of its back */
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {60, 12, 63, 30, 0}},
              {PART_BOX, RGB(0xb2, 0xb1, 0xac), {897, 12, 900, 30, 0}},
              {PART_BOX, RGB(0x5f, 0x60, 0x72), {208, 46, 752, 436, 24}}, /* the window, with its two lines and a light */
              {PART_BOX, RGB(0x8c, 0x24, 0x4c), {232, 60, 728, 63, 0}},
              {PART_BOX, RGB(0x2c, 0x2f, 0x7a), {232, 68, 728, 71, 0}},
              {PART_ROUND, RGB(0xd8, 0x2a, 0x3a), {224, 200, 6}},
              {PART_ROUND, RGB(0xbc, 0xbb, 0xb6), {108, 210, 88}},
              {PART_PILL, RGB(0xbc, 0xbb, 0xb6), {802, 246, 900, 196, 47}}, /* the bed of the two buttons */
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {792, 440, 814, 400, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {816, 440, 838, 400, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {840, 440, 862, 400, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {864, 440, 886, 400, 5}},
              {PART_PILL, RGB(0x9c, 0x9b, 0x98), {888, 440, 910, 400, 5}}},
    .pad = {108, 210, 74, 25, RGB(0x2b, 0x2b, 0x30), RGB(0x17, 0x17, 0x1b), RGB(0x4a, 0x4a, 0x52)},
    .print = RGB(0x3c, 0x3e, 0x7c),
    .big = {RGB(0xa1, 0x2a, 0x55), RGB(0x78, 0x1b, 0x3d)},
    .small = {RGB(0x8a, 0x89, 0x8c), RGB(0x70, 0x6f, 0x73)},
    .buttons = {{802, 246, 37, 0, VMU_BTN_A, "A"},
                {900, 196, 37, 0, VMU_BTN_B, "B"},
                {62, 386, 8, 24, VMU_BTN_MODE, "MODE"},
                {150, 386, 8, 24, VMU_BTN_SLEEP, "SLEEP"}}};

/* the indigo one, as it was held */
static const struct outline violet_side_all = {24, 16, {{300, 22}, {660, 22}, {720, 36}, {776, 46}, {868, 48}, {912, 66}, {934, 110},
    {940, 220}, {938, 340}, {926, 440}, {898, 496}, {840, 516}, {700, 520}, {480, 522}, {260, 520}, {120, 516}, {62, 496}, {34, 440},
    {22, 340}, {20, 220}, {26, 110}, {48, 66}, {92, 48}, {184, 46}}};
static const struct outline violet_side_shell = {24, 14, {{302, 22}, {658, 22}, {716, 38}, {770, 56}, {846, 62}, {886, 82}, {910, 126},
    {922, 220}, {920, 330}, {900, 424}, {866, 482}, {816, 508}, {700, 516}, {480, 520}, {260, 516}, {144, 508}, {94, 482}, {60, 424},
    {40, 330}, {38, 220}, {50, 126}, {74, 82}, {114, 62}, {190, 56}}};
static const struct outline violet_side_glass = {11, 28, {{248, 66}, {712, 66}, {724, 80}, {718, 384}, {704, 414}, {600, 424}, {480, 427},
    {360, 424}, {256, 414}, {242, 384}, {236, 80}}};
static const struct skin violet_side = {
    .screen_x = 264, .screen_y = 80, .zoom = 9,
    .parts = {{PART_BODY, PALE, {2, 4, 958, 540}, NULL, &violet_side_all},
              {PART_RIM, RGB(0x60, 0x60, 0x64), {12, 60}},
              {PART_SHAPE, VIOLET_EDGE, {0}, NULL, &violet_side_shell},
              {PART_SHAPE, VIOLET, {3}, NULL, &violet_side_shell},
              {PART_LIGHT, VIOLET_LIT, {480, 16, 330, 13, 80, 0}}, /* light on its upper edge and its wings */
              {PART_LIGHT, VIOLET_LIT, {110, 84, 90, 22, 34, -16}},
              {PART_LIGHT, VIOLET_LIT, {850, 84, 90, 22, 34, 16}},
              {PART_LIGHT, NIGHT, {480, 536, 480, 60, 40, 0}},
              {PART_PILL, VIOLET_LOW, {452, 25, 508, 25, 10}}, /* the oval of its maker, here a Chao's */
              {PART_PILL, VIOLET, {452, 25, 508, 25, 8}},
              {PART_WORDS, VIOLET_LIT, {480, 15, 0, 0}, "CHAO"},
              {PART_SHAPE, SMOKE_EDGE, {0}, NULL, &violet_side_glass},
              {PART_SHAPE, SMOKE, {4}, NULL, &violet_side_glass},
              {PART_LIGHT, RGB(0x80, 0x84, 0x88), {320, 58, 190, 18, 45, -2}}, /* what the glass mirrors */
              {PART_WORDS, SILVER, {434, 389, 1, 14}, "CHAO"},
              {PART_WORDS, SILVER, {506, 389, 1, 14}, "ADVANCE"},
              {PART_ROUND, SMOKE_EDGE, {800, 116, 6}},
              {PART_ROUND, RGB(0x6a, 0xe0, 0x70), {800, 116, 4}},
              {PART_WORDS, VIOLET_LIT, {842, 107, 0, 0}, "POWER"},
              {PART_PILL, VIOLET_LOW, {118, 336, 176, 320, 15}}, /* the beds of the two small ones */
              {PART_PILL, VIOLET_LOW, {118, 384, 176, 368, 15}},
              {PART_BOX, VIOLET_EDGE, {778, 344, 874, 350, 3}}, /* the slots of its sound */
              {PART_BOX, VIOLET_EDGE, {776, 359, 872, 365, 3}},
              {PART_BOX, VIOLET_EDGE, {774, 374, 870, 380, 3}},
              {PART_BOX, VIOLET_EDGE, {772, 389, 868, 395, 3}},
              {PART_BOX, VIOLET_EDGE, {770, 404, 866, 410, 3}}},
    .pad = {132, 194, 70, 24, PALE, PALE_EDGE, 0},
    .print = VIOLET_LIT,
    .big = {PALE, PALE_EDGE},
    .small = {PALE, PALE_EDGE},
    .buttons = {{790, 236, 36, 0, VMU_BTN_A, "A"},
                {882, 214, 36, 0, VMU_BTN_B, "B"},
                {182, 318, 13, 0, VMU_BTN_MODE, "MODE", -46, -2, 0},
                {182, 366, 13, 0, VMU_BTN_SLEEP, "SLEEP", -46, -2, 0}}};

static const struct skin *const skins[2][VMU_SKINS] = {
    {[VMU_SKIN_VMU] = &vmu_side, [VMU_SKIN_GRAY] = &gray_side, [VMU_SKIN_VIOLET] = &violet_side,
     [VMU_SKIN_DARK] = &dark_side},
    {[VMU_SKIN_VMU] = &vmu, [VMU_SKIN_GRAY] = &gray, [VMU_SKIN_VIOLET] = &violet, [VMU_SKIN_DARK] = &dark}};

const struct skin *skin_of(int upright, int number)
{
    return number > 0 && number < VMU_SKINS ? skins[upright != 0][number] : NULL;
}
