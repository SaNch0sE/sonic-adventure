/* the Vita's texels (engine/vita/texels.c) against the PC's decoder (engine/pc/pvr.cpp), for every texture of the disc's
 * PVM, PVR and PRS files: vita_texels DISC. the smaller levels have no decoder there, so each is held to the mean of the
 * largest: a level in the wrong place or order is far from it */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "disc.h"
#include "pvr.h"
#include "texels.h"

/* pvr.cpp's index of files reads it, which this test never asks for */
extern "C" uint32_t sa_name_id(const char *name) { return name[0] != 0; }

static uint32_t twiddle(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint32_t m = w < h ? w : h, i = 0;

    for (uint32_t b = 0; 1U << b < m; b++) {
        i |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
    }
    return i + (w > h ? x / m : y / m) * m * m;
}
static uint32_t rgba(uint32_t p, uint32_t format)
{
    auto five = [](uint32_t v) { v &= 31; return v << 3 | v >> 2; };
    uint32_t r, g, b, a = 255;

    if (format == TEXELS_8888) {
        return (p & 0xff00ff00U) | (p >> 16 & 0xff) | (p & 0xff) << 16;
    }
    if (format == TEXELS_4444) {
        a = (p >> 12) * 17, r = (p >> 8 & 15) * 17, g = (p >> 4 & 15) * 17, b = (p & 15) * 17;
    } else if (format == TEXELS_565) {
        g = p >> 5 & 63;
        r = five(p >> 11), g = g << 2 | g >> 4, b = five(p);
    } else {
        a = p >> 15 ? 255 : 0, r = five(p >> 10), g = five(p >> 5), b = five(p);
    }
    return r | g << 8 | b << 16 | a << 24;
}
int main(int argc, char **argv)
{
    pc::Disc disc;
    uint32_t seen = 0, differ = 0, refused = 0, levels = 0, far = 0, kinds[256] = {}, linear = 0;

    if (argc != 2) {
        return 2;
    }
    disc.add_root(argv[1]);
    for (const char *dir : {"", "SONICAD", "DPTEX"}) {
        for (const char *suffix : {".PVM", ".PVR", ".PRS"}) {
            for (const std::string &path : disc.list(dir, suffix)) {
                std::vector<uint8_t> raw, plain;

                if (!disc.read(path, raw)) {
                    continue;
                }
                if (!strcmp(suffix, ".PRS") && pc::prs_decode(raw, plain)) {
                    raw = plain;
                }
                for (size_t at = 0; at + 16 <= raw.size(); at += 4) {
                    pc::Image want;
                    std::string why;
                    texels t;

                    if (memcmp(&raw[at], "PVRT", 4) != 0) {
                        continue;
                    }
                    bool real = pc::pvr_decode(raw, static_cast<uint32_t>(at), want, why);
                    if (!texels_head(&raw[at], static_cast<uint32_t>(raw.size() - at), &t)) {
                        refused += real;
                        continue;
                    }
                    seen++;
                    kinds[raw[at + 9]]++;
                    linear += t.linear != 0;
                    uint32_t size = t.format == TEXELS_8888 ? 4 : 2, off = 0;
                    std::vector<uint8_t> got(t.bytes);
                    texels_write(&raw[at], &t, got.data());
                    bool same = real && want.width == t.width && want.height == t.height;
                    double mean = 0;
                    for (uint32_t l = 0; l < t.levels; l++) {
                        uint32_t w = t.width >> l, h = t.height >> l, across = t.linear ? t.linear : w;
                        double sum = 0;

                        for (uint32_t y = 0; y < h; y++) {
                            for (uint32_t x = 0; x < w; x++) {
                                uint32_t p = 0, c, r;

                                memcpy(&p, &got[off + (t.linear ? y * across + x : twiddle(x, y, w, h)) * size], size);
                                c = rgba(p, t.format);
                                sum += (c & 255) + (c >> 8 & 255) + (c >> 16 & 255);
                                if (l == 0 && same) {
                                    memcpy(&r, &want.rgba[(y * w + x) * 4], 4);
                                    same = r == c;
                                }
                            }
                        }
                        sum /= w * h * 3.0;
                        mean = l ? mean : sum;
                        levels += l != 0;
                        far += l != 0 && (sum > mean + 24 || sum < mean - 24);
                        off += across * h * size;
                    }
                    differ += !same || off != t.bytes;
                }
            }
        }
    }
    printf("%u textures, %u differ, %u refused; %u smaller levels, %u far from their largest; %u linear; kinds", seen, differ,
           refused, levels, far, linear);
    for (int i = 0; i < 256; i++) {
        if (kinds[i]) {
            printf(" %#x:%u", i, kinds[i]);
        }
    }
    printf("\n");
    return !seen || differ || refused;
}
