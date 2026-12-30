/* see skins.h. the shapes are drawn after the look of old handhelds, by these numbers alone: no picture, name or mark of
 * anyone's is here */
#include "skins.h"

#include <stddef.h>

#include "../sa1/vmu.h"
#include "vmu_core.h"

#define WHITE RGB(0xff, 0xff, 0xff)
#define NIGHT RGB(0x00, 0x00, 0x00)

/* white with grey blue buttons and its black plugs, as the memory card itself */
#define CARD RGB(0xec, 0xec, 0xea)
#define CARD_EDGE RGB(0xa8, 0xa9, 0xac)
#define CARD_SEAM RGB(0xcd, 0xce, 0xd0)
#define CARD_PRINT RGB(0x6c, 0x6e, 0x74)
#define PLUG RGB(0x34, 0x34, 0x38)
#define STEEL RGB(0x96, 0xa8, 0xc2)
#define STEEL_EDGE RGB(0x6b, 0x7c, 0x98)
#define STEEL_LOW RGB(0x7c, 0x8e, 0xaa)
/* a round pad with its cross in it, one piece */
#define STEEL_PAD(x, y, r) \
    {PART_LIGHT, NIGHT, {(x), (y) + 6, (r) + 12, (r) + 12, 55, 0}}, \
    {PART_ROUND, STEEL_EDGE, {(x), (y), (r)}}, \
    {PART_ROUND, STEEL_LOW, {(x), (y), (r) - 3}}

static const struct outline vmu_all = {11, {{102, 12, 4}, {442, 12, 4}, {443, 34, 6}, {504, 36, 10}, {528, 56, 14}, {520, 746, 34}, {272, 790, 212}, {24, 746, 34}, {16, 56, 14},
    {40, 36, 10}, {101, 34, 6}}};
static const struct outline vmu_shell = {6, {{17, 52, 12}, {272, 34, 240}, {527, 52, 12}, {520, 744, 34}, {272, 788, 212}, {24, 744, 34}}};
static const struct skin vmu = {
    .screen_x = 80, .screen_y = 174, .zoom = 8,
    .parts = {{PART_BODY, CARD_EDGE, {16, 10, 530, 778}, NULL, &vmu_all},
              {PART_BOX, PLUG, {104, 0, 268, 60, 5}}, /* its two plugs */
              {PART_BOX, PLUG, {274, 0, 440, 60, 5}},
              {PART_BOX, RGB(0x52, 0x52, 0x58), {108, 15, 264, 18, 1}},
              {PART_BOX, RGB(0x52, 0x52, 0x58), {278, 15, 436, 18, 1}},
              {PART_SHAPE, CARD_EDGE, {0}, NULL, &vmu_shell},
              {PART_SHAPE, CARD, {3}, NULL, &vmu_shell},
              {PART_LIGHT, WHITE, {272, 44, 260, 16, 90, 0}},
              {PART_LIGHT, NIGHT, {272, 780, 320, 60, 22, 0}},
              {PART_BOX, CARD_SEAM, {52, 40, 54, 780, 0}}, /* the seams at its sides */
              {PART_BOX, CARD_SEAM, {490, 40, 492, 780, 0}},
              {PART_BOX, WHITE, {54, 40, 56, 780, 0}},
              {PART_BOX, WHITE, {492, 40, 494, 780, 0}},
              {PART_LIGHT, RGB(0x80, 0x82, 0x88), {272, 52, 62, 52, 34, 0}}, /* the thumb's hollow */
              {PART_ROUND, CARD, {272, 34, 48}},
              {PART_ROUND, CARD_PRINT, {202, 130, 12}}, /* a mark of its own: a Chao's ball */
              {PART_ROUND, CARD, {202, 130, 8}},
              {PART_ROUND, CARD_PRINT, {202, 130, 3}},
              {PART_WORDS, CARD_PRINT, {268, 118, 1, 0}, "Chaocast"},
              {PART_BOX, RGB(0x9a, 0x9c, 0xa0), {72, 166, 472, 438, 9}}, /* the screen's edge in the body */
              {PART_BOX, RGB(0x5a, 0x66, 0x62), {75, 169, 469, 435, 6}},
              STEEL_PAD(142, 580, 84)},
    .pad = {142, 580, 66, 25, STEEL, STEEL_EDGE, 0},
    .print = CARD_PRINT,
    .big = {STEEL, STEEL_EDGE},
    .small = {STEEL, STEEL_EDGE},
    .buttons = {{320, 640, 42, 0, VMU_BTN_A, "A"},
                {438, 610, 42, 0, VMU_BTN_B, "B"},
                {392, 516, 19, 0, VMU_BTN_MODE, "MODE", 0, -43, 0},
                {292, 526, 19, 0, VMU_BTN_SLEEP, "SLEEP", 0, -43, 0}}};

/* a warm grey brick with a black cross and wine red buttons, a cut lower corner and slots for its sound */
#define BRICK RGB(0xc9, 0xc4, 0xbf)
#define BRICK_EDGE RGB(0x93, 0x8e, 0x8a)
#define BRICK_LOW RGB(0xac, 0xa7, 0xa2)
#define BRICK_LIT RGB(0xe6, 0xe2, 0xde)
#define MAUVE RGB(0x86, 0x83, 0x92)
#define MAUVE_EDGE RGB(0x67, 0x64, 0x74)
#define WINE RGB(0xa2, 0x1c, 0x5c)
#define WINE_EDGE RGB(0x74, 0x12, 0x40)
#define INK RGB(0x35, 0x38, 0x94)
#define RUBBER RGB(0x92, 0x8e, 0x96)
#define RUBBER_EDGE RGB(0x6c, 0x68, 0x70)
#define CROSS RGB(0x26, 0x28, 0x2a)
#define CROSS_EDGE RGB(0x10, 0x11, 0x12)
#define CHALK RGB(0xe0, 0xde, 0xe6)

/* the window, whose lower right corner is the round one */
static const struct outline gray_glass = {4, {{38, 52, 10}, {506, 52, 10}, {506, 416, 76}, {38, 416, 10}}};
static const struct skin gray = {
    .screen_x = 104, .screen_y = 112, .zoom = 8,
    .parts = {{PART_BODY, BRICK_EDGE, {16, 10, 528, 774, 12, 14, 92, 0}},
              {PART_BODY, BRICK, {19, 13, 525, 771, 10, 12, 89, 0}},
              {PART_BOX, BRICK_LIT, {24, 14, 520, 16, 1}},
              {PART_BOX, BRICK_LOW, {19, 38, 525, 40, 0}}, /* the ridge of its back, with two notches */
              {PART_BOX, BRICK_LIT, {19, 40, 525, 42, 0}},
              {PART_BOX, BRICK_LOW, {66, 13, 69, 38, 0}},
              {PART_BOX, BRICK_LOW, {475, 13, 478, 38, 0}},
              {PART_LIGHT, NIGHT, {540, 420, 40, 460, 24, 0}},
              {PART_SHAPE, MAUVE_EDGE, {0}, NULL, &gray_glass},
              {PART_SHAPE, MAUVE, {2}, NULL, &gray_glass},
              {PART_BOX, WINE, {56, 74, 138, 77, 0}}, /* two lines left and right of what it is proud of */
              {PART_BOX, INK, {56, 81, 138, 84, 0}},
              {PART_BOX, WINE, {412, 74, 490, 77, 0}},
              {PART_BOX, INK, {412, 81, 490, 84, 0}},
              {PART_WORDS, CHALK, {217, 70, 0, 0}, "CHAO MATRIX"},
              {PART_WORDS, CHALK, {322, 70, 0, 0}, "WITH TINY BEEPS"},
              {PART_ROUND, MAUVE_EDGE, {71, 196, 7}},
              {PART_ROUND, RGB(0xe0, 0x2c, 0x3c), {71, 196, 5}},
              {PART_WORDS, CHALK, {71, 206, 0, 0}, "BATT."},
              {PART_BOX, RGB(0x55, 0x53, 0x62), {101, 109, 491, 371, 2}},
              {PART_WORDS, INK, {78, 424, 1, 16}, "CHAO"},
              {PART_WORDS, INK, {128, 424, 1, 16}, "BOY"},
              {PART_LIGHT, NIGHT, {140, 566, 92, 92, 26, 0}},
              {PART_PILL, BRICK_LOW, {150, 709, 194, 689, 15}}, /* the beds of the two small ones */
              {PART_PILL, BRICK_LOW, {250, 709, 294, 689, 15}},
              {PART_PILL, BRICK_EDGE, {350, 752, 366, 700, 6}}, /* the slots of its sound, one blind */
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {372, 752, 388, 700, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {394, 752, 410, 700, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {416, 750, 431, 700, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {438, 742, 451, 700, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {460, 730, 469, 700, 5}}},
    .pad = {140, 566, 76, 26, CROSS, CROSS_EDGE, 0},
    .print = INK,
    .big = {WINE, WINE_EDGE},
    .small = {RUBBER, RUBBER_EDGE},
    .buttons = {{322, 602, 41, 0, VMU_BTN_A, "A"},
                {440, 556, 41, 0, VMU_BTN_B, "B"},
                {172, 699, 10, 24, VMU_BTN_MODE, "MODE"},
                {272, 699, 10, 24, VMU_BTN_SLEEP, "SLEEP"}}};

/* indigo with a raised middle between two pale shoulder buttons, and a smoky glass. it is hardly round at the top, and a
 * little at its foot */
#define VIOLET RGB(0x57, 0x43, 0xa6)
#define VIOLET_EDGE RGB(0x32, 0x24, 0x6c)
#define VIOLET_LOW RGB(0x45, 0x34, 0x8a)
#define VIOLET_LIT RGB(0x9a, 0x88, 0xe4)
#define PALE RGB(0xd6, 0xd6, 0xd4)
#define PALE_EDGE RGB(0x8e, 0x8e, 0x90)
#define SMOKE RGB(0x2b, 0x2d, 0x2f)
#define SMOKE_EDGE RGB(0x12, 0x13, 0x14)
#define SILVER RGB(0xd8, 0xd8, 0xda)

/* with the shoulder buttons, the shell alone, and the glass */
static const struct outline violet_all = {7, {{16, 15, 10}, {528, 15, 10}, {526, 694, 26}, {432, 766, 46}, {272, 780, 110}, {112, 766, 46}, {18, 694, 26}}};
static const struct outline violet_shell = {11, {{15, 40, 8}, {120, 38, 12}, {146, 13, 12}, {398, 13, 12}, {424, 38, 12}, {529, 40, 8}, {526, 694, 26}, {432, 766, 46}, {272, 780, 110}, {112, 766, 46}, {18, 694, 26}}};
static const struct outline violet_glass = {5, {{48, 82, 16}, {496, 82, 16}, {490, 420, 36}, {272, 450, 180}, {54, 420, 36}}};
static const struct skin violet = {
    .screen_x = 80, .screen_y = 106, .zoom = 8,
    .parts = {{PART_BODY, VIOLET_EDGE, {14, 10, 530, 778}, NULL, &violet_all},
              {PART_BOX, PALE_EDGE, {18, 12, 150, 50, 6}}, /* the shoulder buttons */
              {PART_BOX, PALE, {20, 15, 150, 50, 5}},
              {PART_BOX, PALE_EDGE, {394, 12, 526, 50, 6}},
              {PART_BOX, PALE, {394, 15, 524, 50, 5}},
              {PART_SHAPE, VIOLET_EDGE, {0}, NULL, &violet_shell},
              {PART_SHAPE, VIOLET, {3}, NULL, &violet_shell},
              {PART_LIGHT, VIOLET_LIT, {272, 20, 150, 12, 80, 0}}, /* light on its upper edge and its flank */
              {PART_LIGHT, VIOLET_LIT, {74, 480, 60, 170, 24, 6}},
              {PART_LIGHT, NIGHT, {272, 786, 330, 74, 40, 0}},
              {PART_LIGHT, NIGHT, {526, 560, 60, 260, 26, 0}},
              {PART_PILL, VIOLET_LOW, {244, 56, 300, 56, 12}}, /* the oval of its maker, here a Chao's */
              {PART_PILL, VIOLET, {244, 56, 300, 56, 10}},
              {PART_WORDS, VIOLET_LIT, {272, 46, 0, 0}, "CHAO"},
              {PART_SHAPE, SMOKE_EDGE, {0}, NULL, &violet_glass},
              {PART_SHAPE, SMOKE, {4}, NULL, &violet_glass},
              {PART_LIGHT, RGB(0x80, 0x84, 0x88), {120, 92, 150, 20, 45, -4}}, /* what the glass mirrors */
              {PART_WORDS, SILVER, {226, 396, 1, 14}, "CHAO"},
              {PART_WORDS, SILVER, {298, 396, 1, 14}, "ADVANCE"},
              {PART_ROUND, SMOKE_EDGE, {478, 484, 6}},
              {PART_ROUND, RGB(0x6a, 0xe0, 0x70), {478, 484, 4}},
              {PART_WORDS, VIOLET_LIT, {478, 492, 0, 0}, "POWER"},
              {PART_PILL, VIOLET_LOW, {212, 726, 246, 716, 13}}, /* the beds of the two small ones */
              {PART_PILL, VIOLET_LOW, {212, 690, 246, 680, 13}},
              {PART_BOX, VIOLET_EDGE, {368, 664, 458, 669, 2}}, /* the slots of its sound */
              {PART_BOX, VIOLET_EDGE, {366, 676, 456, 681, 2}},
              {PART_BOX, VIOLET_EDGE, {364, 688, 454, 693, 2}},
              {PART_BOX, VIOLET_EDGE, {362, 700, 452, 705, 2}},
              {PART_BOX, VIOLET_EDGE, {360, 712, 450, 717, 2}}},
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
static const struct outline vmu_side_all = {11, {{294, 8, 4}, {666, 8, 4}, {667, 26, 6}, {926, 28, 10}, {951, 46, 14}, {945, 518, 34}, {480, 546, 420}, {15, 518, 34}, {9, 46, 14},
    {34, 28, 10}, {293, 26, 6}}};
static const struct outline vmu_side_shell = {6, {{10, 42, 12}, {480, 24, 440}, {950, 42, 12}, {945, 516, 34}, {480, 544, 420}, {15, 516, 34}}};
static const struct skin vmu_side = {
    .screen_x = 264, .screen_y = 128, .zoom = 9,
    .parts = {{PART_BODY, CARD_EDGE, {10, 6, 952, 540}, NULL, &vmu_side_all},
              {PART_BOX, PLUG, {298, 0, 476, 60, 5}}, /* its two plugs */
              {PART_BOX, PLUG, {484, 0, 662, 60, 5}},
              {PART_BOX, RGB(0x52, 0x52, 0x58), {302, 11, 472, 14, 1}},
              {PART_BOX, RGB(0x52, 0x52, 0x58), {488, 11, 658, 14, 1}},
              {PART_SHAPE, CARD_EDGE, {0}, NULL, &vmu_side_shell},
              {PART_SHAPE, CARD, {3}, NULL, &vmu_side_shell},
              {PART_LIGHT, WHITE, {480, 36, 480, 14, 90, 0}},
              {PART_BOX, CARD_SEAM, {218, 30, 220, 540, 0}}, /* its seams */
              {PART_BOX, CARD_SEAM, {740, 30, 742, 540, 0}},
              {PART_BOX, WHITE, {220, 30, 222, 540, 0}},
              {PART_BOX, WHITE, {742, 30, 744, 540, 0}},
              {PART_LIGHT, RGB(0x80, 0x82, 0x88), {480, 42, 58, 42, 34, 0}}, /* the thumb's hollow */
              {PART_ROUND, CARD, {480, 26, 40}},
              {PART_ROUND, CARD_PRINT, {410, 95, 12}}, /* a mark of its own: a Chao's ball */
              {PART_ROUND, CARD, {410, 95, 8}},
              {PART_ROUND, CARD_PRINT, {410, 95, 3}},
              {PART_WORDS, CARD_PRINT, {476, 83, 1, 0}, "Chaocast"},
              {PART_BOX, RGB(0x9a, 0x9c, 0xa0), {256, 120, 704, 424, 9}}, /* the screen's edge in the body */
              {PART_BOX, RGB(0x5a, 0x66, 0x62), {259, 123, 701, 421, 6}},
              STEEL_PAD(120, 238, 78)},
    .pad = {120, 238, 61, 23, STEEL, STEEL_EDGE, 0},
    .print = CARD_PRINT,
    .big = {STEEL, STEEL_EDGE},
    .small = {STEEL, STEEL_EDGE},
    .buttons = {{802, 298, 38, 0, VMU_BTN_A, "A"},
                {892, 266, 38, 0, VMU_BTN_B, "B"},
                {886, 158, 17, 0, VMU_BTN_MODE, "MODE", 0, -41, 0},
                {800, 166, 17, 0, VMU_BTN_SLEEP, "SLEEP", 0, -41, 0}}};

/* the grey one, lying */
static const struct outline gray_side_glass = {4, {{202, 50, 10}, {760, 50, 10}, {760, 448, 70}, {202, 448, 10}}};
static const struct skin gray_side = {
    .screen_x = 284, .screen_y = 100, .zoom = 9,
    .parts = {{PART_BODY, BRICK_EDGE, {6, 8, 954, 538, 12, 14, 64, 0}},
              {PART_BODY, BRICK, {9, 11, 951, 535, 10, 12, 61, 0}},
              {PART_BOX, BRICK_LIT, {14, 12, 946, 14, 1}},
              {PART_BOX, BRICK_LOW, {9, 34, 951, 36, 0}}, /* the ridge of its back, with two notches */
              {PART_BOX, BRICK_LIT, {9, 36, 951, 38, 0}},
              {PART_BOX, BRICK_LOW, {66, 11, 69, 34, 0}},
              {PART_BOX, BRICK_LOW, {891, 11, 894, 34, 0}},
              {PART_SHAPE, MAUVE_EDGE, {0}, NULL, &gray_side_glass},
              {PART_SHAPE, MAUVE, {2}, NULL, &gray_side_glass},
              {PART_BOX, WINE, {222, 68, 344, 71, 0}}, /* two lines left and right of what it is proud of */
              {PART_BOX, INK, {222, 75, 344, 78, 0}},
              {PART_BOX, WINE, {622, 68, 742, 71, 0}},
              {PART_BOX, INK, {622, 75, 742, 78, 0}},
              {PART_WORDS, CHALK, {432, 64, 0, 0}, "CHAO MATRIX"},
              {PART_WORDS, CHALK, {537, 64, 0, 0}, "WITH TINY BEEPS"},
              {PART_ROUND, MAUVE_EDGE, {243, 184, 7}},
              {PART_ROUND, RGB(0xe0, 0x2c, 0x3c), {243, 184, 5}},
              {PART_WORDS, CHALK, {243, 194, 0, 0}, "BATTERY"},
              {PART_BOX, RGB(0x55, 0x53, 0x62), {281, 97, 719, 391, 2}},
              {PART_WORDS, CHALK, {470, 408, 1, 16}, "CHAO"},
              {PART_WORDS, CHALK, {520, 408, 1, 16}, "BOY"},
              {PART_LIGHT, NIGHT, {106, 206, 86, 86, 26, 0}},
              {PART_PILL, BRICK_LOW, {42, 394, 82, 376, 13}}, /* the beds of the two small ones */
              {PART_PILL, BRICK_LOW, {130, 394, 170, 376, 13}},
              {PART_PILL, BRICK_EDGE, {796, 436, 812, 388, 6}}, /* the slots of its sound, one blind */
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {818, 436, 834, 388, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {840, 436, 856, 388, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {862, 436, 878, 388, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {884, 436, 900, 388, 5}},
              {PART_PILL, RGB(0x4e, 0x4a, 0x48), {906, 436, 922, 388, 5}}},
    .pad = {106, 206, 72, 25, CROSS, CROSS_EDGE, 0},
    .print = INK,
    .big = {WINE, WINE_EDGE},
    .small = {RUBBER, RUBBER_EDGE},
    .buttons = {{806, 254, 38, 0, VMU_BTN_A, "A"},
                {898, 218, 38, 0, VMU_BTN_B, "B"},
                {62, 385, 9, 22, VMU_BTN_MODE, "MODE"},
                {150, 385, 9, 22, VMU_BTN_SLEEP, "SLEEP"}}};

/* the indigo one, as it was held */
static const struct outline violet_side_all = {9, {{10, 22, 10}, {200, 12, 12}, {760, 12, 12}, {950, 22, 10}, {954, 452, 26}, {738, 528, 70}, {480, 540, 180}, {222, 528, 70}, {6, 452, 26}}};
static const struct outline violet_side_shell = {11, {{9, 48, 8}, {190, 40, 14}, {236, 11, 14}, {724, 11, 14}, {770, 40, 14}, {951, 48, 8}, {954, 452, 26}, {738, 528, 70}, {480, 540, 180}, {222, 528, 70}, {6, 452, 26}}};
static const struct outline violet_side_glass = {5, {{224, 46, 16}, {736, 46, 16}, {726, 420, 36}, {480, 446, 205}, {234, 420, 36}}};
static const struct skin violet_side = {
    .screen_x = 264, .screen_y = 76, .zoom = 9,
    .parts = {{PART_BODY, VIOLET_EDGE, {2, 8, 958, 540}, NULL, &violet_side_all},
              {PART_FOUR, PALE_EDGE, {8, 22, 226, 10, 226, 54, 8, 54, 0}}, /* the shoulder buttons */
              {PART_FOUR, PALE, {12, 25, 226, 13, 226, 54, 12, 54, 0}},
              {PART_FOUR, PALE_EDGE, {734, 10, 952, 22, 952, 54, 734, 54, 0}},
              {PART_FOUR, PALE, {734, 13, 948, 25, 948, 54, 734, 54, 0}},
              {PART_SHAPE, VIOLET_EDGE, {0}, NULL, &violet_side_shell},
              {PART_SHAPE, VIOLET, {3}, NULL, &violet_side_shell},
              {PART_LIGHT, VIOLET_LIT, {480, 15, 290, 12, 80, 0}}, /* light on its upper edge and its wings */
              {PART_LIGHT, VIOLET_LIT, {110, 64, 110, 16, 40, -3}},
              {PART_LIGHT, VIOLET_LIT, {850, 64, 110, 16, 40, 3}},
              {PART_LIGHT, NIGHT, {480, 546, 520, 60, 40, 0}},
              {PART_PILL, VIOLET_LOW, {452, 29, 508, 29, 10}}, /* the oval of its maker, here a Chao's */
              {PART_PILL, VIOLET, {452, 29, 508, 29, 8}},
              {PART_WORDS, VIOLET_LIT, {480, 19, 0, 0}, "CHAO"},
              {PART_SHAPE, SMOKE_EDGE, {0}, NULL, &violet_side_glass},
              {PART_SHAPE, SMOKE, {4}, NULL, &violet_side_glass},
              {PART_LIGHT, RGB(0x80, 0x84, 0x88), {320, 56, 190, 18, 45, -2}}, /* what the glass mirrors */
              {PART_WORDS, SILVER, {434, 390, 1, 14}, "CHAO"},
              {PART_WORDS, SILVER, {506, 390, 1, 14}, "ADVANCE"},
              {PART_ROUND, SMOKE_EDGE, {800, 116, 6}},
              {PART_ROUND, RGB(0x6a, 0xe0, 0x70), {800, 116, 4}},
              {PART_WORDS, VIOLET_LIT, {842, 107, 0, 0}, "POWER"},
              {PART_PILL, VIOLET_LOW, {108, 336, 166, 320, 15}}, /* the beds of the two small ones */
              {PART_PILL, VIOLET_LOW, {108, 384, 166, 368, 15}},
              {PART_BOX, VIOLET_EDGE, {788, 344, 884, 350, 3}}, /* the slots of its sound */
              {PART_BOX, VIOLET_EDGE, {786, 359, 882, 365, 3}},
              {PART_BOX, VIOLET_EDGE, {784, 374, 880, 380, 3}},
              {PART_BOX, VIOLET_EDGE, {782, 389, 878, 395, 3}},
              {PART_BOX, VIOLET_EDGE, {780, 404, 876, 410, 3}}},
    .pad = {120, 198, 70, 24, PALE, PALE_EDGE, 0},
    .print = VIOLET_LIT,
    .big = {PALE, PALE_EDGE},
    .small = {PALE, PALE_EDGE},
    .buttons = {{796, 236, 37, 0, VMU_BTN_A, "A"},
                {890, 212, 37, 0, VMU_BTN_B, "B"},
                {172, 318, 13, 0, VMU_BTN_MODE, "MODE", -46, -2, 0},
                {172, 366, 13, 0, VMU_BTN_SLEEP, "SLEEP", -46, -2, 0}}};

static const struct skin *const skins[2][VMU_SKINS] = {
    {[VMU_SKIN_VMU] = &vmu_side, [VMU_SKIN_GRAY] = &gray_side, [VMU_SKIN_VIOLET] = &violet_side,
     [VMU_SKIN_DARK] = &dark_side},
    {[VMU_SKIN_VMU] = &vmu, [VMU_SKIN_GRAY] = &gray, [VMU_SKIN_VIOLET] = &violet, [VMU_SKIN_DARK] = &dark}};

const struct skin *skin_of(int upright, int number)
{
    return number > 0 && number < VMU_SKINS ? skins[upright != 0][number] : NULL;
}
