/* a PVRT chunk's texels as the Vita's GPU takes them. the GPU's swizzled order is the PowerVR's twiddled one, and it reads
 * the same 16-bit texels, so most are copied as they are. a quantized texture is written out, since the GPU has no such
 * format. nothing here knows the GPU: engine/tests/vita_texels.cpp holds it to the PC's decoder on the disc's textures */
#ifndef VITA_TEXELS_H
#define VITA_TEXELS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { TEXELS_1555, TEXELS_565, TEXELS_4444, TEXELS_8888 };
struct texels {
    uint32_t width, height;
    uint32_t format; /* TEXELS_* */
    uint32_t levels; /* the largest and those below it, down to 8 by 8 */
    uint32_t linear; /* texels from row to row where the rows lie plain, else 0: swizzled */
    uint32_t bytes; /* every level's, the largest first */
};
/* read chunk's head, which has length bytes in all. 0 for what no game of ours holds */
int texels_head(const uint8_t *chunk, uint32_t length, struct texels *out);
/* write the levels to to, in order and never reading back */
void texels_write(const uint8_t *chunk, const struct texels *texels, void *to);
#ifdef __cplusplus
}
#endif
#endif
