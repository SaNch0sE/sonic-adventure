/* the bodies the VMU's screen can have around it: each is a table in skins.c, for a Vita held upright or sideways, and
 * page.c draws them all. a new one is
 * a new table here, its line in skins[], and its name in ../sa1/vmu.h and hud.c */
#ifndef VMU_SKINS_H
#define VMU_SKINS_H

#include <stdint.h>

#define RGB(r, g, b) (0xff000000U | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

/* the page is 544 by 960 upright, and 960 by 544 sideways. a body ends above PAGE_FOOT_UPRIGHT or PAGE_FOOT_SIDEWAYS
 * (page.h), where the hints begin */
enum part_kind {
    PART_END,
    /* left, top, right, end, then the radius of the upper corners, the lower left and the lower right one, and how much
     * the top and the bottom bow out in the middle */
    PART_BODY,
    PART_BOX,   /* left, top, right, end, the corners' radius. nothing of it is drawn outside the last body */
    PART_ROUND, /* its middle x, y and its radius */
    PART_PILL,  /* from x, y to x, y, and half its width: a slanted line with round ends */
};
struct part {
    enum part_kind kind;
    uint32_t color;
    int16_t of[8];
};

struct skin_button {
    int16_t x, y, r;
    int16_t pill; /* 0 a round one, else half the length of a slanted one, r its half width */
    unsigned button; /* VMU_BTN_* */
    const char *print; /* the word on the body beneath it */
};
struct skin {
    int16_t screen_x, screen_y, zoom; /* the VMU's screen, 48x32 of so many pixels each */
    struct part parts[24]; /* in their order, up to PART_END */
    struct {
        int16_t x, y, r, arm; /* the cross: its middle, its length and half its arms' width */
        uint32_t color, edge, arrows;
    } pad;
    uint32_t print; /* the words' color */
    struct {
        uint32_t color, edge;
    } big, small; /* A and B, and MODE and SLEEP */
    struct skin_button buttons[5]; /* up to one without a button */
};

/* an enum vmu_skin's (../sa1/vmu.h, with its name in the settings file), or NULL where there is none that way, the plain page */
const struct skin *skin_of(int upright, int number);

#endif
