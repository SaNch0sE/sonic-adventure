/* see skins.h. the shapes are drawn after the look of old handhelds, by these numbers alone: no picture, name or mark of
 * anyone's is here */
#include "skins.h"

#include <stddef.h>

#include "../sa1/vmu.h"
#include "vmu_core.h"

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

/* violet with cut corners, a black window and grey buttons */
#define VIOLET RGB(0x5d, 0x53, 0xa6)
#define VIOLET_EDGE RGB(0x37, 0x30, 0x70)
#define VIOLET_LOW RGB(0x4c, 0x43, 0x90)
#define VIOLET_LIT RGB(0x7d, 0x74, 0xc4)
#define PALE RGB(0xcf, 0xcf, 0xd6)
#define PALE_EDGE RGB(0x96, 0x96, 0xa2)
#define VIOLET_PRINT RGB(0xd6, 0xd2, 0xf0)
static const struct skin violet = {
    .screen_x = 56, .screen_y = 104, .zoom = 9,
    .parts = {{PART_BODY, VIOLET_EDGE, {16, 12, 528, 774, -34, -62, -62, 0}},
              {PART_BODY, VIOLET, {20, 16, 524, 770, -32, -60, -60, 0}},
              {PART_BOX, VIOLET_LIT, {52, 18, 492, 21, 1}}, /* the light on its upper edge */
              {PART_FOUR, VIOLET_LOW, {16, 40, 34, 58, 34, 250, 16, 268, 0}}, /* the shoulders' two keys */
              {PART_FOUR, VIOLET_LOW, {510, 58, 528, 40, 528, 268, 510, 250, 0}},
              {PART_BOX, VIOLET_LOW, {38, 66, 506, 436, 14}}, /* the window */
              {PART_BOX, RGB(0x16, 0x16, 0x1e), {42, 70, 502, 432, 11}},
              {PART_ROUND, RGB(0x66, 0xe0, 0x6a), {272, 413, 5}},
              {PART_ROUND, VIOLET_LOW, {142, 596, 96}},
              {PART_PILL, VIOLET_LOW, {376, 722, 440, 722, 4}}, /* the slots of its sound */
              {PART_PILL, VIOLET_LOW, {376, 735, 440, 735, 4}},
              {PART_PILL, VIOLET_LOW, {376, 748, 440, 748, 4}}},
    .pad = {142, 596, 80, 27, PALE, PALE_EDGE, PALE_EDGE},
    .print = VIOLET_PRINT,
    .big = {PALE, PALE_EDGE},
    .small = {PALE, PALE_EDGE},
    .buttons = {{318, 646, 42, 0, VMU_BTN_A, "A"},
                {436, 582, 42, 0, VMU_BTN_B, "B"},
                {274, 494, 16, 0, VMU_BTN_MODE, "MODE"},
                {364, 494, 16, 0, VMU_BTN_SLEEP, "SLEEP"}}};

/* dark satin plastic with a black glass window, shiny black buttons and a blue one */
#define DARK RGB(0x3c, 0x3d, 0x44)
#define DARK_EDGE RGB(0x16, 0x16, 0x1a)
#define SEAM RGB(0x17, 0x17, 0x1b)
#define LIGHT RGB(0xb9, 0xba, 0xc6)
#define WHITE RGB(0xff, 0xff, 0xff)
#define NIGHT RGB(0x00, 0x00, 0x00)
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

/* the violet one, lying, with its two keys at the shoulders */
static const struct skin violet_side = {
    .screen_x = 240, .screen_y = 82, .zoom = 10,
    .parts = {{PART_BODY, VIOLET_EDGE, {6, 8, 954, 538, -58, -44, -44, 0}},
              {PART_BODY, VIOLET, {10, 12, 950, 534, -56, -42, -42, 0}},
              {PART_FOUR, PALE_EDGE, {78, 12, 206, 12, 194, 28, 66, 28, 0}},
              {PART_FOUR, PALE, {80, 14, 201, 14, 192, 26, 72, 26, 0}},
              {PART_FOUR, PALE_EDGE, {754, 12, 882, 12, 894, 28, 766, 28, 0}},
              {PART_FOUR, PALE, {759, 14, 880, 14, 888, 26, 768, 26, 0}},
              {PART_BOX, VIOLET_LIT, {216, 14, 744, 17, 1}}, /* the light on its upper edge */
              {PART_FOUR, VIOLET_LOW, {212, 40, 748, 40, 734, 446, 226, 446, 8}}, /* the window */
              {PART_FOUR, RGB(0x16, 0x16, 0x1e), {216, 44, 744, 44, 730, 442, 230, 442, 6}},
              {PART_ROUND, VIOLET_LOW, {106, 206, 88}},
              {PART_ROUND, RGB(0x66, 0xe0, 0x6a), {924, 98, 5}},
              {PART_PILL, VIOLET_LOW, {800, 404, 884, 404, 4}}, /* the slots of its sound */
              {PART_PILL, VIOLET_LOW, {800, 418, 884, 418, 4}},
              {PART_PILL, VIOLET_LOW, {800, 432, 884, 432, 4}}},
    .pad = {106, 206, 74, 25, PALE, PALE_EDGE, PALE_EDGE},
    .print = VIOLET_PRINT,
    .big = {PALE, PALE_EDGE},
    .small = {PALE, PALE_EDGE},
    .buttons = {{804, 246, 38, 0, VMU_BTN_A, "A"},
                {900, 200, 38, 0, VMU_BTN_B, "B"},
                {146, 342, 14, 0, VMU_BTN_MODE, "MODE", -50, -9, 0},
                {146, 388, 14, 0, VMU_BTN_SLEEP, "SLEEP", -50, -9, 0}}};

static const struct skin *const skins[2][VMU_SKINS] = {
    {[VMU_SKIN_VMU] = &vmu_side, [VMU_SKIN_GRAY] = &gray_side, [VMU_SKIN_VIOLET] = &violet_side,
     [VMU_SKIN_DARK] = &dark_side},
    {[VMU_SKIN_VMU] = &vmu, [VMU_SKIN_GRAY] = &gray, [VMU_SKIN_VIOLET] = &violet, [VMU_SKIN_DARK] = &dark}};

const struct skin *skin_of(int upright, int number)
{
    return number > 0 && number < VMU_SKINS ? skins[upright != 0][number] : NULL;
}
