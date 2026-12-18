/* texels.c's rectangles, whose rows lie plain in the chunk: a movie's
 * picture, YUV422 at 320 by 224, and the title's pictures. each texel of
 * made-up chunks is held to the PowerVR's sum, written here apart from
 * texels.c: a width that isn't a power of two lies in rows of a multiple of
 * 8 texels, padded with 0, and one that is lies swizzled. it prints the ms
 * a 320 by 224 YUV picture takes */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "texels.h"

enum { YUV422 = 3, RECTANGLE = 0x09 };

static uint32_t u16(const uint8_t *at) { return (uint32_t)(at[0] | at[1] << 8); }

static uint32_t clamped(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)v; }

/* the texel at x, y of chunk, as the GPU takes it */
static uint32_t expected(const uint8_t *chunk, uint32_t w, uint32_t x, uint32_t y)
{
    const uint8_t *row = chunk + 16 + y * w * 2;
    uint32_t w0, w1;
    int u, v, luma;

    if (chunk[8] != YUV422) {
        return u16(row + x * 2);
    }
    w0 = u16(row + (x & ~1U) * 2);
    w1 = u16(row + (x | 1U) * 2);
    u = (int)(w0 & 0xff) - 128;
    v = (int)(w1 & 0xff) - 128;
    luma = (int)((x & 1 ? w1 : w0) >> 8);
    return 0xff000000U | clamped(luma + 11 * v / 8) << 16 |
           clamped(luma - 11 * u / 32 - 11 * v / 16) << 8 |
           clamped(luma + 55 * u / 32);
}

static uint32_t twiddled(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint32_t m = w < h ? w : h, i = 0;

    for (uint32_t b = 0; 1U << b < m; b++) {
        i |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
    }
    return i + (w > h ? x / m : y / m) * m * m;
}

static uint8_t *chunk_of(uint32_t format, uint32_t w, uint32_t h, uint32_t *length)
{
    uint32_t size = 8 + w * h * 2;
    uint8_t *chunk = malloc(8 + size);

    if (!chunk) {
        return NULL;
    }
    memcpy(chunk, "PVRT", 4);
    for (int i = 0; i < 4; i++) {
        chunk[4 + i] = (uint8_t)(size >> (8 * i));
    }
    chunk[8] = (uint8_t)format;
    chunk[9] = RECTANGLE;
    chunk[10] = chunk[11] = 0;
    chunk[12] = (uint8_t)w;
    chunk[13] = (uint8_t)(w >> 8);
    chunk[14] = (uint8_t)h;
    chunk[15] = (uint8_t)(h >> 8);
    for (uint32_t i = 16; i < 8 + size; i++) {
        chunk[i] = (uint8_t)rand();
    }
    *length = 8 + size;
    return chunk;
}

/* 0 where every texel and every pad is right */
static int check(uint32_t format, uint32_t w, uint32_t h)
{
    uint32_t length;
    uint8_t *chunk = chunk_of(format, w, h, &length);
    struct texels t;
    uint8_t *out;
    int wrong = 0;

    if (!chunk || !texels_head(chunk, length, &t)) {
        fprintf(stderr, "texels_rows: %ux%u format %u refused\n", w, h, format);
        free(chunk);
        return 1;
    }
    out = malloc(t.bytes);
    memset(out, 0xa5, t.bytes);
    texels_write(chunk, &t, out);
    for (uint32_t y = 0; y < h && !wrong; y++) {
        uint32_t across = t.linear ? t.linear : w;

        for (uint32_t x = 0; x < across && !wrong; x++) {
            uint32_t at = t.linear ? y * across + x : twiddled(x, y, w, h);
            uint32_t got = format == YUV422 ? ((uint32_t *)out)[at] : ((uint16_t *)out)[at];
            uint32_t want = x < w ? expected(chunk, w, x, y) : 0;

            if (got != want) {
                fprintf(stderr, "texels_rows: %ux%u format %u: %u,%u is %08x, not %08x\n", w, h, format, x, y, got,
                        want);
                wrong = 1;
            }
        }
    }
    free(out);
    free(chunk);
    return wrong;
}

static double ms_of_movie_picture(void)
{
    uint32_t length;
    uint8_t *chunk = chunk_of(YUV422, 320, 224, &length);
    struct texels t;
    struct timespec a, b;
    uint8_t *out;

    if (!chunk || !texels_head(chunk, length, &t) || !(out = malloc(t.bytes))) {
        return -1;
    }
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 50; i++) {
        texels_write(chunk, &t, out);
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    free(out);
    free(chunk);
    return ((double)(b.tv_sec - a.tv_sec) * 1e3 + (double)(b.tv_nsec - a.tv_nsec) / 1e6) / 50;
}

int main(void)
{
    static const uint32_t sizes[][2] = {{320, 224}, {64, 48}, {18, 6}, {256, 128}, {64, 256}, {32, 32}};

    srand(1);
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        for (uint32_t format = 0; format <= YUV422; format++) {
            if (check(format, sizes[i][0], sizes[i][1])) {
                return 1;
            }
        }
    }
    printf("texels_rows: a 320x224 YUV picture in %.3f ms\n", ms_of_movie_picture());
    return 0;
}
