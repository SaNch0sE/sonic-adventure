/* the screen filter's drawing on the Vita: see filter.h. the offscreen picture is 960 by 544, as the screen: gxm.c draws
 * into it with the viewport, region clip and states it gives vita2d's frame, so the picture there is the same, bars and
 * all. its depth/stencil surface is made as vita2d makes its frame's: S8D24, tiled, a depth and a stencil buffer of four
 * bytes a sample, cleared at each scene's start as that one is.
 *
 * the filters, baked: the CPU works out each filter's look from its tuning, only when the tuning or the picture's
 * rectangle changes, into small textures and a grid, and the GPU's pass is three taps and a few multiplies a pixel:
 * - the curve warps a 32 by 18 grid of the picture's rectangle: its corners sit where the filter's warp puts the
 *   picture's points, so the picture bends and outside it stays black (the bars' clear). curve 0: a flat grid.
 * - the scanlines are a 544 by 1 texture of weights, one a row of the picture, for the lines tuned (240 or 480 across
 *   the 544), each the average of the shape a quarter row either side of the row's middle, so 480 lines beat less.
 *   for Sharp a second channel holds the wide beam of bright light, and the shader blends the two by the light.
 * - the mask is a 1024 by 2 texture over the screen's columns, repeated down: the screen's, not warped.
 * - light is taken as the square of the picture's value (crt-lottes' SIMPLE_LINEAR_GAMMA, 2.0 for its 2.2): a weight
 *   multiplies the light, so the textures hold its square root, and the value itself is multiplied. what is gain stays
 *   a uniform, with the scale the textures' bytes need.
 * the textures and grid rotate through BAKES copies, so the GPU never reads one being written */
#include "filter.h"
#include "gxm.h"

#include <math.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 960
#define SCREEN_H 544
#define CDRAM_ROUND(n) (((n) + 0x3ffffU) & ~0x3ffffU)
#define GRID_X 32
#define GRID_Y 18
#define POINTS ((GRID_X + 1) * (GRID_Y + 1))
#define INDICES (GRID_X * GRID_Y * 6)
#define MASK_W 1024 /* the screen's 960 columns, a power of two, so its 2 rows may repeat down */
#define MASK_H 2
#define BAKES 4 /* far more than the GPU may still read: a bake a picture at most */
/* the bake memory: the indices, then each bake's grid, scanlines and mask */
#define INDEX_BYTES 8192U
#define GRID_BYTES 10240U
#define SCAN_BYTES 4096U
#define MASK_BYTES (MASK_W * MASK_H * 4U)
#define BAKE_BYTES (GRID_BYTES + SCAN_BYTES + MASK_BYTES)
#define BAKE_MEMORY 0x20000U

/* at: the screen place (NDC); uv: the picture's. tc: the picture; sc: the scanline row; mc: the mask's texel, from
 * the screen pixel */
static const char vertex_source[] =
    "void main(float2 at, float2 uv, out float4 pos : POSITION, out float2 tc : TEXCOORD0, out float2 sc : TEXCOORD1,\n"
    "  out float2 mc : TEXCOORD2) {\n"
    "  pos = float4(at, 0.5f, 1.0f);\n"
    "  tc = uv;\n"
    "  sc = float2(uv.y, 0.5f);\n"
    "  mc = float2((at.x * 480.0f + 480.0f) * (1.0f / 1024.0f), (272.0f - at.y * 272.0f) * 0.5f);\n"
    "}\n";

/* gain: x the scale, y and z CRTS's tonal curve. TONE: Trinitron and Slot mask, BEAM: Sharp */
static const char fragment_source[] =
    "half4 main(float2 tc : TEXCOORD0, float2 sc : TEXCOORD1, float2 mc : TEXCOORD2,\n"
    "  uniform sampler2D picture : TEXUNIT0, uniform sampler2D scan : TEXUNIT1, uniform sampler2D mask : TEXUNIT2,\n"
    "  uniform float4 gain) : COLOR {\n"
    "  half3 c = (half3)tex2D(picture, tc).rgb;\n"
    "  half2 s = (half2)tex2D(scan, sc).rg;\n"
    "  half3 m = (half3)tex2D(mask, mc).rgb;\n"
    "#if BEAM\n"
    "  c *= s.x + (s.y - s.x) * (c * c);\n"
    "#else\n"
    "  c *= s.x;\n"
    "#endif\n"
    "  c *= m * (half)gain.x;\n"
    "#if TONE\n"
    "  half p = max(c.r, max(c.g, c.b));\n"
    "  c *= rsqrt(p * p * (half)gain.y + (half)gain.z);\n"
    "#endif\n"
    "  return half4(c, (half)1.0f);\n"
    "}\n";

/* the three shaders, and each filter's */
enum { TONED, PLAIN, BEAMED, KINDS };
static const int kind_of[FILTERS] = {-1, TONED, TONED, PLAIN, BEAMED};

uint32_t filter_source_mark(uint32_t mark)
{
    for (const char *c = vertex_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    for (const char *c = fragment_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    return mark;
}

struct corner {
    float x, y, u, v;
};

static int ready, failed; /* failed: filter_init gave up, and stays given up */
static vita2d_texture picture; /* its texture, render target, colour and depth/stencil surfaces */
static SceGxmVertexProgram *vertex_program;
static SceGxmFragmentProgram *fragment_program[KINDS]; /* NULL where its shader didn't compile */
static const SceGxmProgramParameter *gain_at[KINDS];
static uint16_t *indices;
static uint8_t *bakes;

/* each bake: its textures, the gain uniform, and what it was made for */
static struct bake {
    SceGxmTexture scan, mask;
    struct corner *grid;
    float gain[4];
    int filter, tune[TUNES];
    float x, width;
} baked[BAKES];
static int bake_at = -1;

/* filter_set's, which the draw thread takes up: seq is odd while it is written */
static struct filter_choice pending, now;
static volatile uint32_t pending_seq;
static uint32_t taken_seq;

/* what filter_init made so far, which a failure gives back. the programs are gxm.c's, kept with shaders.bin's: [0]
 * the vertex shader's, then by kind */
static struct {
    void *block[4];
    const SceGxmProgram *program[1 + KINDS];
    SceGxmShaderPatcherId id[1 + KINDS];
} made;

static void memory_free(void *at)
{
    SceUID block = at ? sceKernelFindMemBlockByAddr(at, 0) : -1;

    if (block >= 0) {
        sceGxmUnmapMemory(at);
        sceKernelFreeMemBlock(block);
    }
}

/* nothing of it has reached the GPU: filter_init fails before any picture draws with it */
static void give_back(void)
{
    SceGxmShaderPatcher *patcher = vita2d_get_shader_patcher();

    for (int k = 0; k < KINDS; k++) {
        if (fragment_program[k]) {
            sceGxmShaderPatcherReleaseFragmentProgram(patcher, fragment_program[k]);
        }
    }
    if (vertex_program) {
        sceGxmShaderPatcherReleaseVertexProgram(patcher, vertex_program);
    }
    for (int i = 0; i < 1 + KINDS; i++) {
        if (made.id[i]) {
            sceGxmShaderPatcherUnregisterProgram(patcher, made.id[i]);
        }
    }
    if (picture.gxm_rtgt) {
        sceGxmDestroyRenderTarget(picture.gxm_rtgt);
    }
    for (int i = 0; i < 4; i++) {
        memory_free(made.block[i]);
    }
    memset(&made, 0, sizeof made);
    memset(&picture, 0, sizeof picture);
    memset(fragment_program, 0, sizeof fragment_program);
    memset(gain_at, 0, sizeof gain_at);
    vertex_program = NULL;
    indices = NULL;
    bakes = NULL;
}

/* a kind's fragment program, or none, which the log tells. its slot in shaders.bin: 1 + kind */
static void fragment_make(int k)
{
    static const char *const names[KINDS] = {"trinitron/slot-mask", "shadow-mask", "sharp"};
    static char source[sizeof fragment_source + 48];
    SceGxmShaderPatcher *patcher = vita2d_get_shader_patcher();
    unsigned long long before = sceKernelGetSystemTimeWide();

    snprintf(source, sizeof source, "#define TONE %d\n#define BEAM %d\n%s", k == TONED, k == BEAMED, fragment_source);
    made.program[1 + k] = gxm_program((uint32_t)(1 + k), source, 1);
    if (!made.program[1 + k]) {
        fprintf(stderr, "filter: %s not compiled\n", names[k]);
        return;
    }
    if (sceGxmShaderPatcherRegisterProgram(patcher, made.program[1 + k], &made.id[1 + k]) < 0) {
        made.id[1 + k] = 0;
        fprintf(stderr, "filter: %s not registered\n", names[k]);
        return;
    }
    if (sceGxmShaderPatcherCreateFragmentProgram(patcher, made.id[1 + k], SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, NULL, made.program[0], &fragment_program[k]) < 0) {
        fragment_program[k] = NULL;
        fprintf(stderr, "filter: %s, no program\n", names[k]);
        return;
    }
    gain_at[k] = sceGxmProgramFindParameterByName(made.program[1 + k], "gain");
    fprintf(stderr, "filter: %s compiled, %.2f ms\n", names[k], (double)(sceKernelGetSystemTimeWide() - before) / 1000);
}

/* every kind's at once, so a later change of filter never waits on the compiler; shaders.bin keeps them for the next
 * start */
static const char *programs_make(void)
{
    SceGxmShaderPatcher *patcher = vita2d_get_shader_patcher();
    const SceGxmVertexStream stream = {sizeof(struct corner), SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    SceGxmVertexAttribute attributes[2];
    const SceGxmProgramParameter *at, *uv;
    int any = 0;

    made.program[0] = gxm_program(0, vertex_source, 0);
    if (!made.program[0]) {
        return "vertex shader not compiled";
    }
    if (sceGxmShaderPatcherRegisterProgram(patcher, made.program[0], &made.id[0]) < 0) {
        made.id[0] = 0;
        return "shader not registered";
    }
    at = sceGxmProgramFindParameterByName(made.program[0], "at");
    uv = sceGxmProgramFindParameterByName(made.program[0], "uv");
    if (!at || !uv) {
        return "vertex shader lost its inputs";
    }
    attributes[0] = (SceGxmVertexAttribute){0, offsetof(struct corner, x), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2,
                                            (uint16_t)sceGxmProgramParameterGetResourceIndex(at)};
    attributes[1] = (SceGxmVertexAttribute){0, offsetof(struct corner, u), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2,
                                            (uint16_t)sceGxmProgramParameterGetResourceIndex(uv)};
    if (sceGxmShaderPatcherCreateVertexProgram(patcher, made.id[0], attributes, 2, &stream, 1, &vertex_program) < 0) {
        vertex_program = NULL;
        return "no shader program";
    }
    for (int k = 0; k < KINDS; k++) {
        fragment_make(k);
        any |= fragment_program[k] != NULL;
    }
    return any ? NULL : "no filter compiled";
}

/* the bakes' textures over their memory, and the grid's indices: two triangles a cell */
static const char *bakes_make(void)
{
    uint16_t *i = indices = (uint16_t *)bakes;

    for (int y = 0; y < GRID_Y; y++) {
        for (int x = 0; x < GRID_X; x++) {
            const uint16_t a = (uint16_t)(y * (GRID_X + 1) + x), c = (uint16_t)(a + GRID_X + 1);

            *i++ = a, *i++ = (uint16_t)(a + 1), *i++ = c;
            *i++ = (uint16_t)(a + 1), *i++ = (uint16_t)(c + 1), *i++ = c;
        }
    }
    for (int b = 0; b < BAKES; b++) {
        uint8_t *at = bakes + INDEX_BYTES + (uint32_t)b * BAKE_BYTES;
        struct bake *k = &baked[b];

        k->grid = (struct corner *)at;
        if (sceGxmTextureInitLinear(&k->scan, at + GRID_BYTES, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, SCREEN_H, 1, 0) < 0 ||
            sceGxmTextureInitLinear(&k->mask, at + GRID_BYTES + SCAN_BYTES, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, MASK_W,
                                    MASK_H, 0) < 0) {
            return "no bake textures";
        }
        sceGxmTextureSetMinFilter(&k->scan, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetMagFilter(&k->scan, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetUAddrMode(&k->scan, SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetVAddrMode(&k->scan, SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetMinFilter(&k->mask, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetMagFilter(&k->mask, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetUAddrMode(&k->mask, SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetVAddrMode(&k->mask, SCE_GXM_TEXTURE_ADDR_REPEAT);
        k->filter = -1;
    }
    bake_at = -1;
    return NULL;
}

int filter_init(void)
{
    /* as vita2d_init makes its frame's: the tiles' width and height, and a depth buffer and a stencil buffer of four
     * bytes a sample each, both given to sceGxmDepthStencilSurfaceInit */
    const uint32_t wide = (SCREEN_W + SCE_GXM_TILE_SIZEX - 1) & ~(SCE_GXM_TILE_SIZEX - 1);
    const uint32_t high = (SCREEN_H + SCE_GXM_TILE_SIZEY - 1) & ~(SCE_GXM_TILE_SIZEY - 1);
    const uint32_t color_bytes = CDRAM_ROUND(SCREEN_W * SCREEN_H * 4U), depth_bytes = CDRAM_ROUND(wide * high * 4U);
    const SceGxmRenderTargetParams target = {0, SCREEN_W, SCREEN_H, 1, SCE_GXM_MULTISAMPLE_NONE, 0, -1};
    unsigned long long before = sceKernelGetSystemTimeWide();
    void *color, *depth, *stencil;
    const char *lacking = NULL;
    int result;

    if (ready || failed) {
        return ready;
    }
    color = made.block[0] = gxm_memory("filter picture", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, color_bytes, 1);
    depth = made.block[1] = color ? gxm_memory("filter depth", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, depth_bytes, 1) : NULL;
    stencil = made.block[2] = depth ? gxm_memory("filter stencil", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, depth_bytes, 1) : NULL;
    bakes = made.block[3] = stencil ? gxm_memory("filter bakes", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, BAKE_MEMORY, 0) : NULL;
    if (!bakes) {
        lacking = "no memory";
    } else if ((result = sceGxmColorSurfaceInit(&picture.gxm_sfc, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR,
                                                  SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
                                                  SCREEN_W, SCREEN_H, SCREEN_W, color)) < 0 ||
               (result = sceGxmDepthStencilSurfaceInit(&picture.gxm_sfd, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
                                                         SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, wide, depth, stencil)) < 0 ||
               (result = sceGxmTextureInitLinear(&picture.gxm_tex, color, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, SCREEN_W,
                                                   SCREEN_H, 0)) < 0) {
        lacking = "no surfaces";
        fprintf(stderr, "filter: surfaces: %#x\n", (unsigned)result);
    } else if ((result = sceGxmCreateRenderTarget(&target, &picture.gxm_rtgt)) < 0) {
        picture.gxm_rtgt = NULL;
        lacking = "no render target";
        fprintf(stderr, "filter: render target: %#x\n", (unsigned)result);
    } else if (!(lacking = bakes_make())) {
        lacking = programs_make();
    }
    if (lacking) {
        give_back();
        failed = 1;
        fprintf(stderr, "filter: %s, staying off\n", lacking);
        return 0;
    }
    /* bilinear: a line's sample, between the picture's rows, blends the two nearest. at a texel's middle it is that
     * texel. never past the edge */
    sceGxmTextureSetMinFilter(&picture.gxm_tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&picture.gxm_tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&picture.gxm_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&picture.gxm_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    picture.data_UID = picture.palette_UID = picture.depth_UID = -1;
    ready = 1;
    fprintf(stderr, "filter: offscreen ready (%u KB), %.2f ms\n", (unsigned)((color_bytes + 2 * depth_bytes + BAKE_MEMORY) / 1024),
            (double)(sceKernelGetSystemTimeWide() - before) / 1000);
    return 1;
}

void filter_set(const struct filter_choice *c)
{
    pending_seq++;
    __sync_synchronize();
    pending = *c;
    __sync_synchronize();
    pending_seq++;
}

int filter_active(void)
{
    uint32_t seq = pending_seq;

    if (seq != taken_seq && !(seq & 1)) {
        struct filter_choice copy;

        __sync_synchronize();
        copy = pending;
        __sync_synchronize();
        if (pending_seq == seq) { /* else filter_set wrote meanwhile: the next picture takes it */
            now = copy;
            taken_seq = seq;
        }
    }
    /* the offscreen picture is made when a filter first comes on, and kept. usually here on the draw thread, where the
     * game's own shaders are compiled too; the panel's first pick makes it on the game thread instead, which is safe
     * only because the draw thread is idle (blocked waiting for the next picture) while the panel shows */
    return now.filter > FILTER_OFF && now.filter < FILTERS && filter_init() && fragment_program[kind_of[now.filter]];
}

SceGxmColorSurface *filter_surface(void)
{
    return &picture.gxm_sfc;
}

void filter_begin(void)
{
    /* the picture's render target, colour surface and depth/stencil surface, no sync object: nothing shows it */
    vita2d_start_drawing_advanced(&picture, 0);
}

/* ---- the looks, from the shaders they come from ----
 *
 * Trinitron and Slot mask, from CRTS (libretro glsl-shaders, crt/shaders/crt-lottes-fast.glsl):
 *
 *      [CRTS] PUBLIC DOMAIN CRT-STYLED SCALAR - 20180120b
 *                      by Timothy Lottes
 *             https://www.shadertoy.com/view/MtSfRK
 *               adapted for RetroArch by hunterk
 *          LICENSE = UNLICENSE (aka PUBLIC DOMAIN)
 *   This is free and unencumbered software released into the public domain. (http://unlicense.org/)
 *
 * CrtsFilter's warp (CRTS_WARP), its windowed-cosine scanlines of thinness 0.5 to 1 (SCANLINE_THINNESS), its aperture
 * grille (MASK 2) and its tonal curve (CRTS_TONE, constants as CrtsTone makes them, contrast 1, no saturation;
 * ratio * peak / (peak * y + z) is c / (peak * y + z)). Slot mask adds the slot breaks of crt-lottes' "very
 * compressed TV style shadow mask" (shadowMask 1, by the same author, public domain): every other row dark,
 * staggered by three columns. Left out: the vignette at the edge (the grid's edge is the picture's).
 *
 * Shadow mask, from crt-lottes (libretro glsl-shaders, crt/shaders/crt-lottes.glsl):
 *
 * PUBLIC DOMAIN CRT STYLED SCAN-LINE SHADER
 *
 *   by Timothy Lottes
 *
 * This is more along the style of a really good CGA arcade monitor.
 * With RGB inputs instead of NTSC.
 * The shadow mask example has the mask rotated 90 degrees for less chromatic aberration.
 *
 * Left it unoptimized to show the theory behind the algorithm.
 *
 * It is an example what I personally would want as a display option for pixel art games.
 * Please take and use, change, or whatever.
 *
 * Its warp, its Gaussian scanlines (Scan, shape 2, hardScan) of the two nearest lines, and its default mask, the
 * stretched VGA style shadow mask (shadowMask 3, maskDark, maskLight), RRGGBB moving three columns a row. Left out:
 * the horizontal filter and bloom.
 *
 * Sharp, from crt-hyllian (libretro glsl-shaders, crt/shaders/hyllian/crt-hyllian.glsl):
 *
 *  Hyllian's CRT Shader
 *
 *  Copyright (C) 2011-2020 Hyllian - sergiogdb@gmail.com
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in
 *  all copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 *  THE SOFTWARE.
 *
 * Its beam: a line's width follows its light (BEAM_MIN_WIDTH 0.86 dark, BEAM_MAX_WIDTH 1 bright), weight exp(-d * d)
 * of d = 4 SCANLINES_STRENGTH times the distance over the width, times COLOR_BOOST; its mask, the file's mask_weights
 * layout 1, classic aperture (magenta, green), by hunterk, public domain. Left out: the horizontal cubic, which at
 * the picture's own columns gives each texel itself, and so anti-ringing. */
enum { CRTS, LOTTES, HYLLIAN };
struct shape {
    int kind;
    float k; /* CRTS thinness, crt-lottes hardScan, crt-hyllian 4 SCANLINES_STRENGTH */
    float width; /* crt-hyllian's beam */
};

/* a line's weight at d lines from its middle */
static float shape_at(const struct shape *s, float d)
{
    float e;

    switch (s->kind) {
    case CRTS:
        e = d * s->k;
        return e >= 0.5F ? 0.0F : cosf(e * 6.28318530718F) * 0.5F + 0.5F;
    case LOTTES:
        return exp2f(s->k * d * d);
    default:
        e = s->k * d / s->width;
        return expf(-e * e);
    }
}

/* the light at y lines down: the two nearest lines' */
static float lines_at(const struct shape *s, float y)
{
    const float y0 = floorf(y - 0.5F) + 0.5F, off = y - y0;

    return shape_at(s, off) + shape_at(s, 1.0F - off);
}

/* the light a shape gives a flat picture, over a line */
static float lines_mean(const struct shape *s)
{
    float sum = 0.0F;

    for (int i = 0; i < 32; i++) {
        sum += lines_at(s, 0.5F + (i + 0.5F) / 32.0F);
    }
    return sum / 32.0F;
}

static float percent(int value)
{
    return value < 0 ? 0.0F : value > 100 ? 1.0F : (float)value / 100.0F;
}

/* bakes c's look for the picture x..x+width into b: its grid, scanlines, mask and gain. each row 0 to 1; brightness
 * 0.5 is each shader's neutral */
static void bake(struct bake *b, const struct filter_choice *c, float x, float width)
{
    const int *t = c->tune[c->filter];
    const float scan = percent(t[TUNE_SCANLINES]), mask = percent(t[TUNE_MASK]), light = percent(t[TUNE_BRIGHTNESS]);
    const float curve = filter_has(c->filter, TUNE_CURVE) ? percent(t[TUNE_CURVE]) : 0.0F;
    const float lines = t[TUNE_LINES] == 480 ? 480.0F : 240.0F, quarter = 0.25F * lines / SCREEN_H;
    struct shape shape[2]; /* dark and bright light's beam: the same but for Sharp */
    float dark = 1.0F - mask, bright = 1.0F, warp_x = 0.0F, warp_y = 0.0F, gain = 1.0F, tone_y = 0.0F, tone_z = 1.0F;
    float weights[2][SCREEN_H], top = 0.0F, mask_top;
    uint8_t *texels;

    switch (c->filter) {
    case FILTER_TRINITRON:
    case FILTER_SLOT_MASK: {
        /* SCANLINE_THINNESS, MASK_INTENSITY 0 to 1; CURVATURE 0 to 0.1 of its 0.25 (0.02 at curve 20, its default),
         * its y warp the picture's height over its width (CRTS: 3/4 for 4:3); brightness a gain of 0.5 to 1.5 before
         * the tonal curve, whose exposure is at most where CRTS's own range ends (thin 1, mask 0) */
        const float thin = 0.5F + 0.5F * scan;
        float mask_light = 0.5F * dark + 0.5F, mid;

        if (c->filter == FILTER_SLOT_MASK) { /* the slot breaks take as much again */
            mask_light *= mask_light;
        }
        mid = 0.18F / ((1.5F - thin) * mask_light);
        mid = mid > 0.72F ? 0.72F : mid;
        tone_y = (mid - 0.18F) / ((1.0F - 0.18F) * mid);
        tone_z = (0.18F - 0.18F * mid) / (mid * (1.0F - 0.18F));
        shape[0] = shape[1] = (struct shape){CRTS, thin, 1.0F};
        warp_x = 0.1F * curve;
        warp_y = warp_x * SCREEN_H / width;
        gain = 0.5F + light;
        break;
    }
    case FILTER_SHADOW_MASK: {
        /* hardScan -2 to -14 (-8 at 50, its default); maskDark 1 - mask, maskLight 1 + mask (0.5, 1.5 at 50, its
         * defaults); warpX 0 to its 0.125, warpY as 0.041 to 0.031, its defaults' ratio, for 4:3; brightBoost 0.5 to
         * 1.5, squared as the light is linear here, and a gain that keeps the scanlines' light as at hardScan -8 */
        const struct shape plain = {LOTTES, -8.0F, 1.0F};
        const float boost = 0.5F + light;

        shape[0] = shape[1] = (struct shape){LOTTES, -2.0F - 12.0F * scan, 1.0F};
        bright = 1.0F + mask;
        warp_x = 0.125F * curve;
        warp_y = warp_x * (0.041F / 0.031F) * (4.0F / 3.0F) * SCREEN_H / width;
        gain = boost * boost * lines_mean(&plain) / lines_mean(&shape[0]);
        break;
    }
    default: {
        /* SCANLINES_STRENGTH 0 to 1 (0.58 its default), COLOR_BOOST 1.25 at 50 with a gain that keeps the light as
         * at strength 0.58, MASK_INTENSITY 0 to 1; no curve */
        const struct shape plain = {HYLLIAN, 4.0F * 0.58F, 0.93F}, middle = {HYLLIAN, 4.0F * scan, 0.93F};

        shape[0] = (struct shape){HYLLIAN, 4.0F * scan, 0.86F};
        shape[1] = (struct shape){HYLLIAN, 4.0F * scan, 1.0F};
        gain = 1.25F * (0.5F + light) * lines_mean(&plain) / lines_mean(&middle);
        break;
    }
    }

    /* the grid: the picture's points, a regular grid q, go where the warp sends them, the p whose warp
     * p * (1 + p.y^2 warp_x, 1 + p.x^2 warp_y) is q, found by iterating */
    for (int j = 0; j <= GRID_Y; j++) {
        for (int i = 0; i <= GRID_X; i++) {
            const float qx = (float)i / GRID_X * 2.0F - 1.0F, qy = (float)j / GRID_Y * 2.0F - 1.0F;
            float px = qx, py = qy;
            struct corner *v = &b->grid[j * (GRID_X + 1) + i];

            for (int n = 0; n < 8 && (warp_x > 0.0F || warp_y > 0.0F); n++) {
                px = qx / (1.0F + py * py * warp_x);
                py = qy / (1.0F + px * px * warp_y);
            }
            v->x = (x + (px * 0.5F + 0.5F) * width) / (SCREEN_W / 2.0F) - 1.0F;
            v->y = -py;
            v->u = (x + (qx * 0.5F + 0.5F) * width) / SCREEN_W;
            v->v = qy * 0.5F + 0.5F;
        }
    }

    /* the scanlines: each row's light, the square roots in bytes over the largest */
    for (int r = 0; r < SCREEN_H; r++) {
        const float y = (r + 0.5F) * lines / SCREEN_H;

        for (int s = 0; s < 2; s++) {
            weights[s][r] = sqrtf(0.5F * (lines_at(&shape[s], y - quarter) + lines_at(&shape[s], y + quarter)));
            top = weights[s][r] > top ? weights[s][r] : top;
        }
    }
    top = top > 0.001F ? top : 0.001F;
    texels = (uint8_t *)b->grid + GRID_BYTES;
    for (int r = 0; r < SCREEN_H; r++) {
        texels[r * 4] = (uint8_t)(weights[0][r] / top * 255.0F + 0.5F);
        texels[r * 4 + 1] = (uint8_t)(weights[1][r] / top * 255.0F + 0.5F);
        texels[r * 4 + 2] = 0;
        texels[r * 4 + 3] = 255;
    }

    /* the mask, by the screen's pixel middle px, py; its bytes the square roots over the largest */
    dark = sqrtf(dark);
    bright = sqrtf(bright);
    mask_top = bright;
    texels += SCAN_BYTES;
    for (int y = 0; y < MASK_H; y++) {
        for (int i = 0; i < MASK_W; i++) {
            const float px = i + 0.5F, py = y + 0.5F;
            float m[3] = {dark, dark, dark}, row = 1.0F, f;
            uint8_t *at = texels + (y * MASK_W + i) * 4;

            switch (c->filter) {
            case FILTER_SLOT_MASK:
                f = px / 6.0F - floorf(px / 6.0F);
                f = (py + (f < 0.5F ? 1.0F : 0.0F)) * 0.5F;
                row = f - floorf(f) < 0.5F ? dark : 1.0F;
                /* fall through: the grille */
            case FILTER_TRINITRON:
                f = px / 3.0F - floorf(px / 3.0F);
                m[f < 1.0F / 3.0F ? 0 : f < 2.0F / 3.0F ? 1 : 2] = bright;
                break;
            case FILTER_SHADOW_MASK:
                f = (px + py * 3.0F + 0.5F) / 6.0F;
                f -= floorf(f);
                m[f < 1.0F / 3.0F ? 0 : f < 2.0F / 3.0F ? 1 : 2] = bright;
                break;
            default: /* magenta, green */
                f = px * 0.5F - floorf(px * 0.5F);
                m[1] = f < 0.5F ? dark : bright;
                m[0] = m[2] = f < 0.5F ? bright : dark;
                break;
            }
            for (int k = 0; k < 3; k++) {
                at[k] = (uint8_t)(m[k] * row / mask_top * 255.0F + 0.5F);
            }
            at[3] = 255;
        }
    }

    b->gain[0] = top * mask_top * sqrtf(gain);
    b->gain[1] = tone_y;
    b->gain[2] = tone_z;
    b->gain[3] = 0.0F;
}

int filter_present(float x, float width, const struct filter_choice *c)
{
    SceGxmContext *context = vita2d_get_context();
    struct bake *b;
    void *buffer;
    int f, kind;

    if (!c) {
        c = &now;
    }
    f = c->filter;
    if (!ready || f <= FILTER_OFF || f >= FILTERS || !fragment_program[kind = kind_of[f]]) {
        return 0;
    }
    b = bake_at >= 0 ? &baked[bake_at] : NULL;
    if (!b || b->filter != f || memcmp(b->tune, c->tune[f], sizeof b->tune) != 0 || b->x != x || b->width != width) {
        unsigned long long before = sceKernelGetSystemTimeWide();

        bake_at = (bake_at + 1) % BAKES;
        b = &baked[bake_at];
        bake(b, c, x, width);
        b->filter = f;
        memcpy(b->tune, c->tune[f], sizeof b->tune);
        b->x = x;
        b->width = width;
        fprintf(stderr, "filter: %s baked, %.2f ms\n", filter_key(f), (double)(sceKernelGetSystemTimeWide() - before) / 1000);
    }
    sceGxmSetViewport(context, SCREEN_W / 2.0F, SCREEN_W / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(context, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
    sceGxmSetCullMode(context, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(context, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(context, SCE_GXM_DEPTH_WRITE_DISABLED);
    if (width < SCREEN_W || (filter_has(f, TUNE_CURVE) && c->tune[f][TUNE_CURVE] > 0)) { /* the bars, the curve's edge */
        vita2d_set_clear_color(0xff000000U);
        vita2d_clear_screen();
    }
    sceGxmSetVertexProgram(context, vertex_program);
    sceGxmSetFragmentProgram(context, fragment_program[kind]);
    if (gain_at[kind] && sceGxmReserveFragmentDefaultUniformBuffer(context, &buffer) >= 0) {
        sceGxmSetUniformDataF(buffer, gain_at[kind], 0, 4, b->gain);
    }
    sceGxmSetFragmentTexture(context, 0, &picture.gxm_tex);
    sceGxmSetFragmentTexture(context, 1, &b->scan);
    sceGxmSetFragmentTexture(context, 2, &b->mask);
    sceGxmSetVertexStream(context, 0, b->grid);
    sceGxmDraw(context, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, INDICES);
    return 1;
}

vita2d_texture *filter_picture(void)
{
    return ready ? &picture : NULL;
}
