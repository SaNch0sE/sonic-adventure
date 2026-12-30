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

/* violet and round, with a black window and grey buttons */
static const struct skin violet = {
    .screen_x = 56, .screen_y = 104, .zoom = 9,
    .parts = {{PART_BODY, RGB(0x3c, 0x34, 0x78), {16, 12, 528, 772, 74, 120, 120, 10}},
              {PART_BODY, RGB(0x5d, 0x53, 0xa6), {20, 16, 524, 768, 71, 117, 117, 10}},
              {PART_BOX, RGB(0x4e, 0x45, 0x92), {16, 470, 30, 640, 7}}, /* the grips */
              {PART_BOX, RGB(0x4e, 0x45, 0x92), {514, 470, 528, 640, 7}},
              {PART_BOX, RGB(0x4e, 0x45, 0x92), {36, 66, 508, 434, 42}}, /* the window */
              {PART_BOX, RGB(0x16, 0x16, 0x1e), {40, 70, 504, 430, 39}},
              {PART_ROUND, RGB(0x66, 0xe0, 0x6a), {272, 412, 5}},
              {PART_ROUND, RGB(0x4e, 0x45, 0x92), {142, 596, 96}},
              {PART_PILL, RGB(0x4e, 0x45, 0x92), {238, 738, 306, 738, 4}}, /* the slots of its sound */
              {PART_PILL, RGB(0x4e, 0x45, 0x92), {238, 751, 306, 751, 4}}},
    .pad = {142, 596, 80, 27, RGB(0xcf, 0xcf, 0xd6), RGB(0x9a, 0x9a, 0xa6), RGB(0x9a, 0x9a, 0xa6)},
    .print = RGB(0xd6, 0xd2, 0xf0),
    .big = {RGB(0xcf, 0xcf, 0xd6), RGB(0x9a, 0x9a, 0xa6)},
    .small = {RGB(0xcf, 0xcf, 0xd6), RGB(0x9a, 0x9a, 0xa6)},
    .buttons = {{318, 646, 42, 0, VMU_BTN_A, "A"},
                {436, 582, 42, 0, VMU_BTN_B, "B"},
                {274, 494, 16, 0, VMU_BTN_MODE, "MODE"},
                {364, 494, 16, 0, VMU_BTN_SLEEP, "SLEEP"}}};

#define DARK RGB(0x45, 0x46, 0x4e)
#define DARK_EDGE RGB(0x2a, 0x2b, 0x31)
#define DARK_LOW RGB(0x35, 0x36, 0x3d)
#define COAL RGB(0x17, 0x17, 0x1b)
#define COAL_EDGE RGB(0x06, 0x06, 0x08)

/* dark grey with a black window, a round black pad and black buttons, upright */
static const struct skin dark = {
    .screen_x = 56, .screen_y = 96, .zoom = 9,
    .parts = {{PART_BODY, DARK_EDGE, {16, 12, 528, 772, 60, 60, 60, 8}},
              {PART_BODY, DARK, {20, 16, 524, 768, 57, 57, 57, 8}},
              {PART_BOX, DARK_LOW, {34, 56, 510, 424, 40}}, /* the window */
              {PART_BOX, COAL, {38, 60, 506, 420, 37}},
              {PART_ROUND, RGB(0xe0, 0x30, 0x30), {272, 402, 5}},
              {PART_ROUND, DARK_LOW, {146, 596, 100}},
              {PART_ROUND, COAL_EDGE, {146, 596, 94}},
              {PART_ROUND, COAL, {146, 596, 91}},
              {PART_PILL, DARK_LOW, {226, 720, 318, 720, 4}}, /* the slots of its sound */
              {PART_PILL, DARK_LOW, {226, 734, 318, 734, 4}},
              {PART_PILL, DARK_LOW, {226, 748, 318, 748, 4}}},
    .pad = {146, 596, 78, 25, RGB(0x2a, 0x2a, 0x30), COAL_EDGE, RGB(0x60, 0x60, 0x6a)},
    .print = RGB(0xc4, 0xc5, 0xce),
    .big = {COAL, COAL_EDGE},
    .small = {COAL, COAL_EDGE},
    .buttons = {{320, 640, 42, 0, VMU_BTN_A, "A"},
                {436, 580, 42, 0, VMU_BTN_B, "B"},
                {278, 492, 17, 0, VMU_BTN_MODE, "MODE"},
                {368, 492, 17, 0, VMU_BTN_SLEEP, "SLEEP"}}};

/* and sideways, wide with its round ends, as such a one was held */
static const struct skin dark_side = {
    .screen_x = 240, .screen_y = 62, .zoom = 10,
    .parts = {{PART_BODY, DARK_EDGE, {8, 8, 952, 458, 120, 104, 104, 10}},
              {PART_BODY, DARK, {12, 12, 948, 454, 117, 101, 101, 10}},
              {PART_BOX, DARK_LOW, {206, 34, 754, 420, 44}}, /* the window */
              {PART_BOX, COAL, {210, 38, 750, 416, 41}},
              {PART_ROUND, RGB(0xe0, 0x30, 0x30), {226, 222, 4}},
              {PART_ROUND, DARK_LOW, {110, 206, 86}},
              {PART_ROUND, COAL_EDGE, {110, 206, 80}},
              {PART_ROUND, COAL, {110, 206, 77}},
              {PART_PILL, DARK_LOW, {72, 336, 148, 336, 4}}, /* the slots of its sound */
              {PART_PILL, DARK_LOW, {78, 350, 154, 350, 4}},
              {PART_PILL, DARK_LOW, {86, 364, 162, 364, 4}}},
    .pad = {110, 206, 66, 21, RGB(0x2a, 0x2a, 0x30), COAL_EDGE, RGB(0x60, 0x60, 0x6a)},
    .print = RGB(0xc4, 0xc5, 0xce),
    .big = {COAL, COAL_EDGE},
    .small = {COAL, COAL_EDGE},
    .buttons = {{806, 256, 34, 0, VMU_BTN_A, "A"},
                {888, 212, 34, 0, VMU_BTN_B, "B"},
                {814, 118, 13, 0, VMU_BTN_MODE, "MODE"},
                {882, 118, 13, 0, VMU_BTN_SLEEP, "SLEEP"}}};

static const struct skin *const skins[2][VMU_SKINS] = {
    {[VMU_SKIN_DARK] = &dark_side},
    {[VMU_SKIN_VMU] = &vmu, [VMU_SKIN_GRAY] = &gray, [VMU_SKIN_VIOLET] = &violet, [VMU_SKIN_DARK] = &dark}};

const struct skin *skin_of(int upright, int number)
{
    return number > 0 && number < VMU_SKINS ? skins[upright != 0][number] : NULL;
}
