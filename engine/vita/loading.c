/* the screen while the game's data loads, before the picture's renderer starts: a framebuffer of its own that the
 * CPU draws, a line of text in a small font of its own, as no art of the game is in yet, and a bar that fills */
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <stdint.h>
#include <string.h>

#include "../sa1/words.h"
#include "loading.h"

#define WIDTH 960
#define HEIGHT 544
#define BLOCK 0x200000 /* WIDTH * HEIGHT * 4, up to the 256 KB the video memory's blocks go by */

#define BACK 0xff3a1a0aU  /* A8B8G8R8: a deep blue */
#define FRAME 0xffffffffU
#define FILL 0xffe08a1aU  /* Sonic's blue */
#define EMPTY 0xff5a2e14U

#define BAR_W 600
#define BAR_H 24
#define BAR_X ((WIDTH - BAR_W) / 2)
#define BAR_Y 300
#define SCALE 4

static SceUID block = -1;
static uint32_t *pixels;
static unsigned shown = ~0U;

/* 5 by 7 glyphs, a row a byte, its 5 low bits left to right */
static const struct glyph {
    char c;
    uint8_t rows[7];
} glyphs[] = {
    {'C', {14,17,16,16,16,17,14}}, {'H', {17,17,17,31,17,17,17}},
    {'R', {30,17,17,30,20,18,17}}, {'U', {17,17,17,17,17,17,14}}, {'J', {7,2,2,2,2,18,12}},
    {'P', {30,17,17,30,16,16,16}}, {'S', {15,16,16,14,1,1,30}}, {'B', {30,17,17,30,17,17,30}},
    {'F', {31,16,16,30,16,16,16}}, {'K', {17,18,20,24,20,18,17}}, {'Q', {14,17,17,17,21,18,13}},
    {'V', {17,17,17,17,17,10,4}}, {'W', {17,17,17,21,21,21,10}}, {'X', {17,17,10,4,10,17,17}},
    {'Y', {17,17,17,10,4,4,4}}, {'Z', {31,1,2,4,8,16,31}},
    {'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}}, {'D', {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e}},
    {'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}}, {'G', {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f}},
    {'I', {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}},
    {'M', {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}}, {'T', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'0', {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}}, {'1', {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}},
    {'2', {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}}, {'3', {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e}},
    {'4', {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}}, {'5', {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e}},
    {'6', {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}}, {'7', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}}, {'9', {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}},
    {'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
};

static void box(int x, int y, int w, int h, uint32_t colour)
{
    for (int row = y; row < y + h; row++) {
        for (int col = x; col < x + w; col++) {
            pixels[row * WIDTH + col] = colour;
        }
    }
}

/* the text in the player's language, or in English where a letter has no glyph */
static const char *drawable(const char *english)
{
    const char *words = tr(english);

    for (const char *s = words; *s; s++) {
        size_t g = 0;

        while (g < sizeof glyphs / sizeof *glyphs && glyphs[g].c != *s) {
            g++;
        }
        if (*s != ' ' && g == sizeof glyphs / sizeof *glyphs) {
            return english;
        }
    }
    return words;
}

/* text, centred on the screen's width, its top at y; a character with no glyph is a space */
static void text(const char *s, int y, uint32_t colour)
{
    int x = (WIDTH - (int)strlen(s) * 6 * SCALE + SCALE) / 2;

    for (; *s; s++, x += 6 * SCALE) {
        for (unsigned g = 0; g < sizeof glyphs / sizeof *glyphs; g++) {
            if (glyphs[g].c != *s) {
                continue;
            }
            for (int row = 0; row < 7; row++) {
                for (int col = 0; col < 5; col++) {
                    if (glyphs[g].rows[row] >> (4 - col) & 1) {
                        box(x + col * SCALE, y + row * SCALE, SCALE, SCALE, colour);
                    }
                }
            }
        }
    }
}

void loading_open(void)
{
    SceDisplayFrameBuf frame = {sizeof frame};

    block = sceKernelAllocMemBlock("loading", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, BLOCK, NULL);
    if (block < 0 || sceKernelGetMemBlockBase(block, (void **)&pixels) < 0) {
        block = -1;
        return;
    }
    box(0, 0, WIDTH, HEIGHT, BACK);
    text(drawable(TR("LOADING GAME DATA")), 220, FRAME);
    box(BAR_X - 4, BAR_Y - 4, BAR_W + 8, BAR_H + 8, FRAME);
    box(BAR_X, BAR_Y, BAR_W, BAR_H, EMPTY);
    frame.base = pixels;
    frame.pitch = WIDTH;
    frame.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    frame.width = WIDTH;
    frame.height = HEIGHT;
    sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

void loading_progress(unsigned done, unsigned total)
{
    unsigned percent = total ? (unsigned)((unsigned long long)done * 100 / total) : 100;
    char line[5];
    int n = 0;

    if (block < 0 || percent == shown) {
        return;
    }
    shown = percent > 100 ? 100 : percent;
    box(BAR_X, BAR_Y, BAR_W * (int)shown / 100, BAR_H, FILL);
    if (shown >= 100) {
        line[n++] = '1';
    }
    if (shown >= 10) {
        line[n++] = (char)('0' + shown / 10 % 10);
    }
    line[n++] = (char)('0' + shown % 10);
    line[n++] = '%';
    line[n] = 0;
    box(0, 360, WIDTH, 7 * SCALE, BACK);
    text(line, 360, FRAME);
}

void loading_close(void)
{
    SceDisplayFrameBuf none = {sizeof none};

    if (block < 0) {
        return;
    }
    /* no frame shows black, so the block can go before the renderer gives the display its own */
    sceDisplaySetFrameBuf(&none, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    sceKernelFreeMemBlock(block);
    block = -1;
    pixels = NULL;
}
