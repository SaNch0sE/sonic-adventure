#include "texels.h"

#include <string.h>

enum { YUV422 = 3 };
enum {
    TWIDDLED = 0x01, TWIDDLED_MIPS = 0x02, VQ = 0x03, VQ_MIPS = 0x04, RECTANGLE = 0x09, STRIDE = 0x0b,
    RECTANGLE_TWIDDLED = 0x0d, SMALL_VQ = 0x10, SMALL_VQ_MIPS = 0x11, TWIDDLED_MIPS_ALT = 0x12
};
enum { SIDE_MOST = 1024, LEAST_LEVEL = 8 };

static uint32_t u16(const uint8_t *at) { uint16_t v; memcpy(&v, at, 2); return v; }
static int power_of_two(uint32_t n) { return n && !(n & (n - 1)); }

struct layout {
    int vq, mips, rows;
    uint32_t codes;
};

static int layout_of(const uint8_t *chunk, uint32_t w, struct layout *out)
{
    uint32_t kind = chunk[9];
    int small = kind == SMALL_VQ || kind == SMALL_VQ_MIPS;

    out->vq = small || kind == VQ || kind == VQ_MIPS;
    out->mips = kind == TWIDDLED_MIPS || kind == TWIDDLED_MIPS_ALT || kind == VQ_MIPS || kind == SMALL_VQ_MIPS;
    out->rows = kind == RECTANGLE || kind == STRIDE;
    out->codes = !small ? 256 : w <= 16 ? 16 : w == 32 ? (out->mips ? 64 : 32) : w == 64 && !out->mips ? 128 : 256;
    return out->vq || out->mips || out->rows || kind == TWIDDLED || kind == RECTANGLE_TWIDDLED;
}

/* where the level of side w starts among the texels, the smaller ones ahead of it */
static uint32_t level_at(const struct layout *l, uint32_t w)
{
    uint32_t at = l->vq ? l->codes * 8 : 0;

    if (!l->mips) {
        return at;
    }
    if (l->vq) {
        at += 1;
        for (uint32_t s = 2; s < w; s <<= 1) {
            at += (s / 2) * (s / 2);
        }
    } else {
        at += 2;
        for (uint32_t s = 1; s < w; s <<= 1) {
            at += s * s * 2;
        }
    }
    return at;
}

int texels_head(const uint8_t *chunk, uint32_t length, struct texels *out)
{
    struct layout l;
    uint32_t w, h, size, taken;

    if (length < 16 || memcmp(chunk, "PVRT", 4) != 0) {
        return 0;
    }
    size = (uint32_t)(u16(chunk + 4) | u16(chunk + 6) << 16);
    w = u16(chunk + 12);
    h = u16(chunk + 14);
    if (size < 8 || size > length - 8 || !w || !h || w > SIDE_MOST || h > SIDE_MOST || chunk[8] > YUV422 ||
        !layout_of(chunk, w, &l)) {
        return 0;
    }
    if ((!l.rows && (!power_of_two(w) || !power_of_two(h))) || (l.mips && w != h) || (l.vq && (w < 2 || h < 2)) ||
        (chunk[8] == YUV422 && (w % 2 || h % 2))) {
        return 0;
    }
    taken = l.vq ? (w / 2) * (h / 2) : w * h * 2;
    if (level_at(&l, w) > size - 8 || taken > size - 8 - level_at(&l, w)) {
        return 0;
    }
    out->width = w;
    out->height = h;
    out->format = chunk[8] == YUV422 ? TEXELS_8888 : chunk[8];
    out->linear = power_of_two(w) && power_of_two(h) ? 0 : (w + 7) & ~7U;
    out->levels = 0;
    out->bytes = 0;
    do {
        uint32_t lw = out->linear ? out->linear : w >> out->levels;

        out->bytes += lw * (h >> out->levels) * (out->format == TEXELS_8888 ? 4 : 2);
        out->levels++;
    } while (l.mips && w >> out->levels >= LEAST_LEVEL);
    return 1;
}

static uint32_t held(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)v; }

/* the two texels of YUV422's words, U and Y0 then V and Y1, as ARGB. its weights are multiples of 11/32 */
static void yuv(uint32_t w0, uint32_t w1, uint32_t out[2])
{
    int u = (int)(w0 & 0xff) - 128, v = (int)(w1 & 0xff) - 128;
    int red = 11 * v / 8, green = -(11 * u / 32) - 11 * v / 16, blue = 55 * u / 32;
    uint32_t y[2] = {w0 >> 8, w1 >> 8};

    for (int i = 0; i < 2; i++) {
        out[i] = 0xff000000U | held((int)y[i] + red) << 16 | held((int)y[i] + green) << 8 | held((int)y[i] + blue);
    }
}

/* four words of a 2 by 2 block, twiddled: down, then right */
static void block_yuv(const uint8_t *four, uint32_t *to)
{
    uint32_t above[2], below[2];

    yuv(u16(four), u16(four + 4), above);
    yuv(u16(four + 2), u16(four + 6), below);
    to[0] = above[0];
    to[1] = below[0];
    to[2] = above[1];
    to[3] = below[1];
}

/* bits 0, 2, 4... of v, as a number */
static uint32_t even_bits(uint32_t v)
{
    v &= 0x55555555U;
    v = (v | v >> 1) & 0x33333333U;
    v = (v | v >> 2) & 0x0f0f0f0fU;
    v = (v | v >> 4) & 0x00ff00ffU;
    return (v | v >> 8) & 0xffffU;
}

static uint32_t from_rows(const uint8_t *texels, uint32_t format, uint32_t w, uint32_t x, uint32_t y)
{
    uint32_t pair[2];

    if (format != TEXELS_8888) {
        return u16(texels + (y * w + x) * 2);
    }
    yuv(u16(texels + (y * w + (x & ~1U)) * 2), u16(texels + (y * w + (x | 1)) * 2), pair);
    return pair[x & 1];
}

/* plain rows, as a picture of a movie lies: each row made in ordinary memory, which the cache holds, then copied out
 * whole. the GPU's memory, which the CPU writes past the cache, takes a row's copy far faster than a texel at a time */
static void write_rows(const uint8_t *texels, const struct texels *t, uint8_t *to)
{
    uint32_t row[SIDE_MOST];
    uint32_t w = t->width, across = t->linear, size = t->format == TEXELS_8888 ? 4 : 2;

    memset(row, 0, sizeof row);
    for (uint32_t y = 0; y < t->height; y++, texels += w * 2, to += across * size) {
        if (t->format == TEXELS_8888) {
            for (uint32_t x = 0; x < w; x += 2) {
                yuv(u16(texels + x * 2), u16(texels + x * 2 + 2), row + x);
            }
        } else {
            memcpy(row, texels, w * 2);
        }
        memcpy(to, row, across * size);
    }
}

void texels_write(const uint8_t *chunk, const struct texels *t, void *to)
{
    const uint8_t *texels = chunk + 16;
    uint16_t *half = to;
    uint32_t *word = to;
    struct layout l;

    layout_of(chunk, t->width, &l);
    if (l.rows && t->linear) {
        write_rows(texels, t, to);
        return;
    }
    if (l.rows) {
        uint32_t across = t->linear ? t->linear : t->width;
        uint32_t m = t->width < t->height ? t->width : t->height;

        for (uint32_t i = 0; i < across * t->height; i++) {
            uint32_t x = i % across, y = i / across, texel;

            if (!t->linear) {
                uint32_t tile = i / (m * m), in = i % (m * m);

                x = even_bits(in >> 1) + (t->width > t->height ? tile * m : 0);
                y = even_bits(in) + (t->width > t->height ? 0 : tile * m);
            }
            texel = x < t->width ? from_rows(texels, t->format, t->width, x, y) : 0;
            if (t->format == TEXELS_8888) {
                word[i] = texel;
            } else {
                half[i] = (uint16_t)texel;
            }
        }
        return;
    }
    for (uint32_t level = 0; level < t->levels; level++) {
        uint32_t w = t->width >> level, count = w * (t->height >> level);
        const uint8_t *at = texels + level_at(&l, w);

        if (!l.vq && t->format != TEXELS_8888) {
            memcpy(half, at, count * 2);
            half += count;
            continue;
        }
        for (uint32_t i = 0; i < count / 4; i++) {
            const uint8_t *four = l.vq ? texels + (at[i] % l.codes) * 8 : at + i * 8;

            if (t->format == TEXELS_8888) {
                block_yuv(four, word);
                word += 4;
            } else {
                memcpy(half, four, 8);
                half += 4;
            }
        }
    }
}
