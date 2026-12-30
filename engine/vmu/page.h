/* what lies around the VMU's screen as the Vita shows it by itself, held sideways or upright, drawn here so that a PC
 * shows the very pixels (page.c) */
#ifndef VMU_PAGE_H
#define VMU_PAGE_H

#include <stdint.h>

/* upright, the Vita is turned clockwise: its right side is at the bottom, the stick under the left thumb and the
 * buttons under the right one */
#define PAGE_W 544
#define PAGE_H 960

/* where the VMU's 48x32 lies on the upright page, in whole pixels to one of its own */
struct page_screen {
    int x, y, zoom;
};
struct page_screen page_screen(int skin);

/* the page with its words, a pixel 0xAABBGGRR: a skin's body on black (skins.h), or for 0 the plain background */
void page_draw(int skin, uint32_t page[PAGE_H][PAGE_W]);

/* the body's buttons, from 0 on until it gives 0: where one shows that it is pressed */
struct page_spot {
    int x, y, r;
    unsigned button;
};
int page_spot(int skin, int i, struct page_spot *out);

/* what a finger at x, y touches: the VMU's buttons (VMU_BTN_* of vmu_core.h), or one of the port's own */
#define PAGE_TURN 0x100
#define PAGE_SKIN 0x200
#define PAGE_COLORS 0x400
unsigned page_touched(int skin, int x, int y);

/* the right stick, or a finger on the Vita's screen, turned as the Vita is: its own axes in, the page's out */
void page_turn_stick(int *x, int *y);
void page_turn_touch(int *x, int *y);

#endif
