/* a body around the VMU's screen, as page.c draws it, and the file it comes from (skin.c). docs/vita/skins.md tells a
 * player how such a file is written */
#ifndef VMU_SKIN_H
#define VMU_SKIN_H

#include <stddef.h>
#include <stdint.h>

#define RGB(r, g, b) (0xff000000U | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

/* the page is 544 by 960 upright, and 960 by 544 sideways. a body ends above PAGE_FOOT_UPRIGHT or PAGE_FOOT_SIDEWAYS
 * (page.h), where the hints begin */
enum part_kind {
    /* left, top, right, end, then the radius of the upper corners, the lower left and the lower right one, and how much
     * the top and the bottom bow out in the middle. the parts after it stay on it */
    PART_BODY,
    PART_BOX,   /* left, top, right, end, the corners' radius */
    PART_ROUND, /* its middle x, y and its radius */
    PART_PILL,  /* from x, y to x, y, and half its width: a line with round ends */
    PART_FOUR,  /* four corners x, y, one after another, and a radius that lies around them */
    PART_WINDOW, /* a PART_FOUR that PART_BAND goes by */
    /* light on the plastic, or shadow where its color is dark. how strong is in percent, in its middle */
    PART_LIGHT, /* a soft oval: its middle x, y, its two radii, how strong, and its turn in degrees */
    PART_BAND,  /* a soft line around the window: how far from it, how wide, how strong above, below, left and right */
    PART_RIM,   /* along the body's edge, inside: how wide, how strong */
    PART_DOTS,  /* holes: the first's middle x, y, how many beside and below another, the step, their radius */
    PART_SHAPE, /* its outline in color, so many pixels further in than it says */
    PART_WORDS, /* words: their middle x, their top y, 0 small or 1 large, and how much they lean in percent */
};
/* a shape of any corners, one after another: where each lies, and how far before and after it the edge begins to bend
 * round it. a PART_BODY can have one too: its first four numbers are then the box it lies in, and the others 0 */
#define OUTLINE_CORNERS 12
struct outline {
    int16_t count;
    int16_t at[OUTLINE_CORNERS][3];
};
struct part {
    enum part_kind kind;
    uint32_t color;
    int16_t of[9];
    const char *words;
    const struct outline *outline;
};

struct skin_button {
    int16_t x, y, r;
    int16_t pill; /* 0 a round one, else half the length of a slanted one, r its half width */
    unsigned button; /* VMU_BTN_* */
    const char *print; /* the word on the body */
    int16_t print_x, print_y; /* its middle and top from the button's middle, or 0, 0 for right beneath it */
    uint32_t color, edge;
};
#define SKIN_PARTS 96
#define SKIN_OUTLINES 6
#define SKIN_BUTTONS 4
struct skin {
    int16_t screen_x, screen_y, zoom; /* the VMU's screen, 48x32 of so many pixels each */
    int glossy; /* 1 where the buttons are shiny. else they are soft plastic, lit from above */
    uint32_t print; /* the words' color */
    int parts;
    struct part part[SKIN_PARTS]; /* in their order */
    int outlines;
    struct outline outline[SKIN_OUTLINES];
    struct {
        int16_t x, y, r, arm; /* the cross: its middle, its length and half its arms' width */
        uint32_t color, edge, arrows; /* no color: its parts draw it whole. no arrows: a dent in its middle */
    } pad;
    struct skin_button button[SKIN_BUTTONS];
};

/* a file's two bodies, for a Vita held sideways and upright, of which one can be missing */
#define SKIN_WORDS 1024
struct skin_file {
    int has[2];
    struct skin way[2];
    char words[SKIN_WORDS];
};
/* read text into out. it gives 1 where the whole file is right. else it gives 0, with what is wrong in error, as
 * "line 12: ...", and out is not to be used */
#define SKIN_BYTES 65536 /* a longer file is refused */
int skin_read(const char *text, size_t length, struct skin_file *out, char *error, size_t room);

#endif
