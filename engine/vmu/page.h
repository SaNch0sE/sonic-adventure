/* all that lies around the VMU's screen as the Vita shows it by itself, held sideways or upright, drawn here so that a PC
 * shows the very pixels (page.c) */
#ifndef VMU_PAGE_H
#define VMU_PAGE_H

#include <stdint.h>

/* upright, the Vita is turned clockwise: its right side is at the bottom, the stick under the left thumb and the
 * buttons under the right one. the page is 544 wide and 960 high then, and the other way round sideways */
#define PAGE_LONG 960
#define PAGE_SHORT 544
#define PAGE_FOOT_UPRIGHT 790
#define PAGE_FOOT_SIDEWAYS 464

struct skin;
struct page_kind {
    int upright;
    const struct skin *skin; /* or NULL, for the plain page */
    const char *trouble; /* what the plain page tells, or NULL */
};

/* where the VMU's 48x32 lies on the page, in whole pixels to one of its own */
struct page_screen {
    int x, y, zoom;
};
struct page_screen page_screen(struct page_kind kind);

/* the page with its words, row by row, a pixel 0xAABBGGRR: a skin's body on black (skins.h), or the plain background */
void page_draw(struct page_kind kind, uint32_t *page);
/* how much of it is drawn, in percent, for another thread to show meanwhile */
extern volatile int page_percent;

/* the body's buttons, from 0 on until it gives 0: where one shows that it is pressed */
struct page_spot {
    int x, y, r;
    unsigned button;
};
int page_spot(struct page_kind kind, int i, struct page_spot *out);

/* what a finger at x, y touches: the VMU's buttons (VMU_BTN_* of vmu_core.h), or one of the port's own. the body's own
 * buttons are for the thumbs of an upright Vita: sideways they are a picture */
#define PAGE_TURN 0x100
#define PAGE_SKIN 0x200
#define PAGE_COLORS 0x400
unsigned page_touched(struct page_kind kind, int x, int y);

/* the right stick, or a finger on the Vita's screen, turned as an upright Vita is: its own axes in, the page's out */
void page_turn_stick(int *x, int *y);
void page_turn_touch(int *x, int *y);

#endif
