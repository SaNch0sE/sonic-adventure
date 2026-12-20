/* the screen filter's drawing on the Vita: see filter.h. the offscreen picture is 960 by 544, as the screen: gxm.c draws
 * into it with the viewport, region clip and states it gives vita2d's frame, so the picture there is the same, bars and
 * all. its depth/stencil surface is made as vita2d makes its frame's: S8D24, tiled, a depth and a stencil buffer of four
 * bytes a sample, cleared at each scene's start as that one is.
 *
 * the filters' shaders, one pass each and two taps a pixel. the picture is the CRT's input: its columns are the
 * picture's own, its rows the lines tuned (240 or 480 across the 544), each line sampled at its middle with the
 * texture's bilinear filter. each shader weighs the two lines nearest a pixel by its own scanline shape, taken at a
 * quarter pixel either side of the pixel's middle and averaged, so 480 lines on 544 rows beat less (moire). light is
 * made linear as the square of the picture's value and back by the square root, as crt-lottes' SIMPLE_LINEAR_GAMMA does
 * it with 2.2. the tuning comes as uniforms each picture (tuned()), so a change never compiles anything */
#include "filter.h"
#include "gxm.h"

#include <malloc.h>
#include <math.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 960
#define SCREEN_H 544
#define CDRAM_ROUND(n) (((n) + 0x3ffffU) & ~0x3ffffU)
#define SLOTS 64 /* quads' corners, each picture's in turn: far more than the GPU may still read */

/* tc: 0 to 1 across the picture's rectangle, top left first. pix: the screen pixel's middle, p + 0.5, for the masks,
 * which are the screen's and not warped */
static const char vertex_source[] =
    "void main(float2 at, float2 uv, out float4 pos : POSITION, out float2 tc : TEXCOORD0, out float2 pix : TEXCOORD1) {\n"
    "  pos = float4(at, 0.5f, 1.0f);\n"
    "  tc = uv;\n"
    "  pix = float2(at.x * 480.0f + 480.0f, 272.0f - at.y * 272.0f);\n"
    "}\n";

/* the uniforms, each a float4, by name; tuned() fills them. area is every shader's: the picture's left u, its width in
 * u, the lines, and a quarter pixel in lines */
enum { AREA, WARP, LOOK, MORE, UNIFORMS };
static const char *const uniform_names[UNIFORMS] = {"area", "warp", "look", "more"};

/* Trinitron and Slot mask, from CRTS:
 *
 *      [CRTS] PUBLIC DOMAIN CRT-STYLED SCALAR - 20180120b
 *                      by Timothy Lottes
 *             https://www.shadertoy.com/view/MtSfRK
 *               adapted for RetroArch by hunterk
 *          LICENSE = UNLICENSE (aka PUBLIC DOMAIN)
 *   This is free and unencumbered software released into the public domain. (http://unlicense.org/)
 *
 * (libretro glsl-shaders, crt/shaders/crt-lottes-fast.glsl.) CrtsFilter as its CRTS_2_TAP form with CRTS_WARP and
 * CRTS_TONE: the warp and its edge (CORNER 3), the windowed-cosine scanlines of thinness look.x, the mask, and the
 * tonal curve, whose constants tuned() makes as CrtsTone does (contrast 1, no saturation). ratio * peak / (peak * y + z)
 * is written as c / (peak * y + z). Trinitron's mask is CRTS's aperture grille (MASK 2, look.y the dark channels);
 * Slot mask adds to it the slot breaks of crt-lottes' "very compressed TV style shadow mask" (shadowMask 1, by the same
 * author, public domain): every other row dark, staggered by three columns. look.z: the brightness gain, before the
 * curve */
static const char crts_source[] =
    "float4 main(float2 tc : TEXCOORD0, float2 pix : TEXCOORD1, uniform sampler2D picture : TEXUNIT0,\n"
    "  uniform float4 area, uniform float4 warp, uniform float4 look, uniform float4 more) : COLOR {\n"
    "  float2 p = tc * 2.0f - 1.0f;\n"
    "  p *= float2(1.0f + p.y * p.y * warp.x, 1.0f + p.x * p.x * warp.y);\n"
    "  float vin = (1.0f - (1.0f - saturate(p.x * p.x)) * (1.0f - saturate(p.y * p.y))) * 1.001f;\n"
    "  vin = saturate((1.0f - vin) * area.z);\n"
    "  float2 t = p * 0.5f + 0.5f;\n"
    "  float y = t.y * area.z;\n"
    "  float y0 = floor(y - 0.5f) + 0.5f;\n"
    "  float off = y - y0;\n"
    "  float u = area.x + t.x * area.y;\n"
    "  float3 a = tex2D(picture, float2(u, y0 / area.z)).rgb;\n"
    "  float3 b = tex2D(picture, float2(u, (y0 + 1.0f) / area.z)).rgb;\n"
    "  a *= a;\n"
    "  b *= b;\n"
    "  float4 d = abs(float4(off - area.w, off + area.w, 1.0f - off + area.w, 1.0f - off - area.w));\n"
    "  float4 s = cos(min(d * look.x, float4(0.5f, 0.5f, 0.5f, 0.5f)) * 6.28318530718f) * 0.5f + 0.5f;\n"
    "  float3 c = (a * (s.x + s.y) + b * (s.z + s.w)) * (0.5f * vin * look.z);\n"
    "  float x = frac(pix.x * (1.0f / 3.0f));\n"
    "  float3 xs = float3(x, x, x);\n"
    "  float3 m = look.y + (1.0f - look.y) * (step(float3(0.0f, 1.0f / 3.0f, 2.0f / 3.0f), xs) -\n"
    "    step(float3(1.0f / 3.0f, 2.0f / 3.0f, 2.0f), xs));\n"
    "#if SLOT\n"
    "  float odd = 1.0f - step(0.5f, frac(pix.x * (1.0f / 6.0f)));\n"
    "  m *= lerp(1.0f, look.y, 1.0f - step(0.5f, frac((pix.y + odd) * 0.5f)));\n"
    "#endif\n"
    "  c *= m;\n"
    "  float peak = max(1.0f / (256.0f * 65536.0f), max(c.r, max(c.g, c.b)));\n"
    "  c *= 1.0f / (peak * more.y + more.z);\n"
    "  return float4(sqrt(c), 1.0f);\n"
    "}\n";

/* Shadow mask, from crt-lottes:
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
 * (libretro glsl-shaders, crt/shaders/crt-lottes.glsl.) Warp, the edge test, the Gaussian scanlines (Scan, shape 2,
 * hardScan look.x) of the two nearest lines, and its default mask, the stretched VGA style shadow mask (shadowMask 3,
 * maskDark look.y, maskLight look.z), RRGGBB moving three columns a row. Its horizontal filter and bloom are left out:
 * the columns are the picture's own. look.w: brightBoost, and a gain that keeps the average light of the scanlines
 * as at hardScan -8 */
static const char lottes_source[] =
    "float4 main(float2 tc : TEXCOORD0, float2 pix : TEXCOORD1, uniform sampler2D picture : TEXUNIT0,\n"
    "  uniform float4 area, uniform float4 warp, uniform float4 look) : COLOR {\n"
    "  float2 p = tc * 2.0f - 1.0f;\n"
    "  p *= float2(1.0f + p.y * p.y * warp.x, 1.0f + p.x * p.x * warp.y);\n"
    "  float2 t = p * 0.5f + 0.5f;\n"
    "  float2 edge = step(float2(0.0001f, 0.0001f), t) * step(t, float2(0.9999f, 0.9999f));\n"
    "  float y = t.y * area.z;\n"
    "  float y0 = floor(y - 0.5f) + 0.5f;\n"
    "  float off = y - y0;\n"
    "  float u = area.x + t.x * area.y;\n"
    "  float3 a = tex2D(picture, float2(u, y0 / area.z)).rgb;\n"
    "  float3 b = tex2D(picture, float2(u, (y0 + 1.0f) / area.z)).rgb;\n"
    "  a *= a;\n"
    "  b *= b;\n"
    "  float4 d = float4(off - area.w, off + area.w, 1.0f - off + area.w, 1.0f - off - area.w);\n"
    "  float4 g = exp2(look.x * d * d);\n"
    "  float3 c = (a * (g.x + g.y) + b * (g.z + g.w)) * (0.5f * look.w * edge.x * edge.y);\n"
    "  float x = frac((pix.x + pix.y * 3.0f + 0.5f) * (1.0f / 6.0f));\n"
    "  float3 xs = float3(x, x, x);\n"
    "  c *= look.y + (look.z - look.y) * (step(float3(0.0f, 1.0f / 3.0f, 2.0f / 3.0f), xs) -\n"
    "    step(float3(1.0f / 3.0f, 2.0f / 3.0f, 2.0f), xs));\n"
    "  return float4(sqrt(c), 1.0f);\n"
    "}\n";

/* Sharp, from crt-hyllian (libretro glsl-shaders, crt/shaders/hyllian/crt-hyllian.glsl):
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
 * Its mask is the file's mask_weights layout 1, classic aperture (magenta, green), by hunterk, public domain. The
 * beam: each line's width follows its light (BEAM_MIN_WIDTH look.y, BEAM_MAX_WIDTH look.z), d = 4 SCANLINES_STRENGTH
 * (look.x) times the distance over the width, weight exp(-d * d), times COLOR_BOOST (look.w, with a gain that keeps
 * the average light as at strength 0.58). The horizontal cubic is left out: the columns are the picture's own, where
 * it gives each texel itself, and so is anti-ringing. more.x: the mask's dark (1 - MASK_INTENSITY) */
static const char hyllian_source[] =
    "float4 main(float2 tc : TEXCOORD0, float2 pix : TEXCOORD1, uniform sampler2D picture : TEXUNIT0,\n"
    "  uniform float4 area, uniform float4 look, uniform float4 more) : COLOR {\n"
    "  float y = tc.y * area.z;\n"
    "  float y0 = floor(y - 0.5f) + 0.5f;\n"
    "  float off = y - y0;\n"
    "  float u = area.x + tc.x * area.y;\n"
    "  float3 c0 = tex2D(picture, float2(u, y0 / area.z)).rgb;\n"
    "  float3 c1 = tex2D(picture, float2(u, (y0 + 1.0f) / area.z)).rgb;\n"
    "  c0 *= c0;\n"
    "  c1 *= c1;\n"
    "  float3 w0 = look.x / (look.y + (look.z - look.y) * c0 + 0.0000001f);\n"
    "  float3 w1 = look.x / (look.y + (look.z - look.y) * c1 + 0.0000001f);\n"
    "  float3 da = (off - area.w) * w0;\n"
    "  float3 db = (off + area.w) * w0;\n"
    "  float3 dc = (1.0f - off + area.w) * w1;\n"
    "  float3 dd = (1.0f - off - area.w) * w1;\n"
    "  float3 c = (c0 * (exp(-da * da) + exp(-db * db)) + c1 * (exp(-dc * dc) + exp(-dd * dd))) * (0.5f * look.w);\n"
    "  float g = step(0.5f, frac(pix.x * 0.5f));\n"
    "  c *= float3(1.0f, more.x, 1.0f) + (float3(more.x, 1.0f, more.x) - float3(1.0f, more.x, 1.0f)) * g;\n"
    "  return float4(sqrt(c), 1.0f);\n"
    "}\n";

/* each filter's source: a define and the body */
static const char *source_of(int filter, char *room, size_t size)
{
    switch (filter) {
    case FILTER_TRINITRON:
    case FILTER_SLOT_MASK:
        snprintf(room, size, "#define SLOT %d\n%s", filter == FILTER_SLOT_MASK, crts_source);
        return room;
    case FILTER_SHADOW_MASK:
        return lottes_source;
    case FILTER_SHARP:
        return hyllian_source;
    default:
        return NULL;
    }
}

uint32_t filter_source_mark(uint32_t mark)
{
    const char *const sources[4] = {vertex_source, crts_source, lottes_source, hyllian_source};

    for (int i = 0; i < 4; i++) {
        for (const char *c = sources[i]; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    }
    return mark;
}

struct corner {
    float x, y, u, v;
};

static int ready, failed; /* failed: filter_init gave up, and stays given up */
static vita2d_texture picture; /* its texture, render target, colour and depth/stencil surfaces */
static SceGxmVertexProgram *vertex_program;
static SceGxmFragmentProgram *fragment_program[FILTERS]; /* by filter, NULL where its shader didn't compile */
static const SceGxmProgramParameter *uniform_at[FILTERS][UNIFORMS];
static struct corner *corners;
static uint32_t corner_at;

/* filter_set's, which the draw thread takes up: seq is odd while it is written */
static struct filter_choice pending, now;
static volatile uint32_t pending_seq;
static uint32_t taken_seq;

/* what filter_init made so far, which a failure gives back. the programs are gxm.c's, kept with shaders.bin's: [0]
 * the vertex shader's, then by filter */
static struct {
    void *block[4];
    const SceGxmProgram *program[FILTERS];
    SceGxmShaderPatcherId id[FILTERS];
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

    for (int f = 0; f < FILTERS; f++) {
        if (fragment_program[f]) {
            sceGxmShaderPatcherReleaseFragmentProgram(patcher, fragment_program[f]);
        }
    }
    if (vertex_program) {
        sceGxmShaderPatcherReleaseVertexProgram(patcher, vertex_program);
    }
    for (int i = 0; i < FILTERS; i++) {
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
    memset(uniform_at, 0, sizeof uniform_at);
    vertex_program = NULL;
    corners = NULL;
}

/* a filter's fragment program, or none, which the log tells. its slot in shaders.bin: 1 + filter */
static void fragment_make(int f)
{
    static char room[sizeof crts_source + 32];
    SceGxmShaderPatcher *patcher = vita2d_get_shader_patcher();
    unsigned long long before = sceKernelGetSystemTimeWide();

    made.program[f] = gxm_program((uint32_t)f, source_of(f, room, sizeof room), 1);
    if (!made.program[f]) {
        fprintf(stderr, "filter: %s not compiled\n", filter_key(f));
        return;
    }
    if (sceGxmShaderPatcherRegisterProgram(patcher, made.program[f], &made.id[f]) < 0) {
        made.id[f] = 0;
        fprintf(stderr, "filter: %s not registered\n", filter_key(f));
        return;
    }
    if (sceGxmShaderPatcherCreateFragmentProgram(patcher, made.id[f], SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, NULL, made.program[0], &fragment_program[f]) < 0) {
        fragment_program[f] = NULL;
        fprintf(stderr, "filter: %s, no program\n", filter_key(f));
        return;
    }
    for (int i = 0; i < UNIFORMS; i++) {
        uniform_at[f][i] = sceGxmProgramFindParameterByName(made.program[f], uniform_names[i]);
    }
    fprintf(stderr, "filter: %s compiled, %.2f ms\n", filter_key(f), (double)(sceKernelGetSystemTimeWide() - before) / 1000);
}

/* every filter's at once, so a later change of filter never waits on the compiler; shaders.bin keeps them for the
 * next start */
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
    for (int f = FILTER_OFF + 1; f < FILTERS; f++) {
        fragment_make(f);
        any |= fragment_program[f] != NULL;
    }
    return any ? NULL : "no filter compiled";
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
    corners = made.block[3] = stencil ? gxm_memory("filter corners", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 4096, 0) : NULL;
    if (!corners) {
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
    } else {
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
    fprintf(stderr, "filter: offscreen ready (%u KB), %.2f ms\n", (unsigned)((color_bytes + 2 * depth_bytes + 4096) / 1024),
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
    /* the offscreen picture is made when a filter first comes on, here on the draw thread, where the game's own
     * shaders are compiled too, and kept */
    return now.filter > FILTER_OFF && now.filter < FILTERS && filter_init() && fragment_program[now.filter];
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

/* the two nearest lines' weights for a scanline shape, averaged over a line: the light a shape gives a flat picture */
static float lines_mean(float (*weight)(float, float), float k)
{
    float sum = 0.0F;

    for (int i = 0; i < 32; i++) {
        const float at = (i + 0.5F) / 32.0F;

        sum += weight(at, k) + weight(1.0F - at, k);
    }
    return sum / 32.0F;
}

static float lottes_scan(float d, float hard) /* Gaus, shape 2 */
{
    return exp2f(hard * d * d);
}

static float hyllian_beam(float d, float strength) /* at the beam's middle width, 0.93 */
{
    const float e = strength * d / 0.93F;

    return expf(-e * e);
}

static float percent(int value)
{
    return value < 0 ? 0.0F : value > 100 ? 1.0F : (float)value / 100.0F;
}

/* each shader's uniforms from the tuning, each row 0 to 1. brightness 0.5 is each shader's neutral */
static void tuned(const struct filter_choice *c, float x, float width, float u[UNIFORMS][4])
{
    const int *t = c->tune[c->filter];
    const float scan = percent(t[TUNE_SCANLINES]), mask = percent(t[TUNE_MASK]), curve = percent(t[TUNE_CURVE]);
    const float light = percent(t[TUNE_BRIGHTNESS]), lines = t[TUNE_LINES] == 480 ? 480.0F : 240.0F;

    memset(u, 0, sizeof(float) * UNIFORMS * 4);
    u[AREA][0] = x / SCREEN_W;
    u[AREA][1] = width / SCREEN_W;
    u[AREA][2] = lines;
    u[AREA][3] = 0.25F * lines / SCREEN_H; /* a quarter pixel, in lines */
    switch (c->filter) {
    case FILTER_TRINITRON:
    case FILTER_SLOT_MASK: {
        /* SCANLINE_THINNESS, MASK_INTENSITY 0 to 1; CURVATURE 0 to 0.1 of its 0.25 (0.02 at curve 20, its default),
         * its y warp the picture's height over its width (CRTS: 3/4 for 4:3) */
        const float thin = 0.5F + 0.5F * scan, dark = 1.0F - mask, warp = 0.1F * curve;
        float mask_light = 0.5F * dark + 0.5F, mid;

        if (c->filter == FILTER_SLOT_MASK) { /* the slot breaks take as much again */
            mask_light *= mask_light;
        }
        /* CrtsTone(1, 0, thin, dark): its exposure, at most where CRTS's own range ends (thin 1, mask 0) */
        mid = 0.18F / ((1.5F - thin) * mask_light);
        mid = mid > 0.72F ? 0.72F : mid;
        u[WARP][0] = warp;
        u[WARP][1] = warp * SCREEN_H / width;
        u[LOOK][0] = thin;
        u[LOOK][1] = dark;
        u[LOOK][2] = 0.5F + light;
        u[MORE][1] = (mid - 0.18F) / ((1.0F - 0.18F) * mid);
        u[MORE][2] = (0.18F - 0.18F * mid) / (mid * (1.0F - 0.18F));
        break;
    }
    case FILTER_SHADOW_MASK: {
        /* hardScan -2 to -14 (-8 at 50, its default); maskDark 1 - mask, maskLight 1 + mask (0.5, 1.5 at 50, its
         * defaults); warpX 0 to its 0.125, warpY as 0.041 to 0.031, its defaults' ratio, for 4:3; brightBoost 0.5 to
         * 1.5, squared as the light is linear here */
        const float hard = -2.0F - 12.0F * scan, warp = 0.125F * curve, boost = 0.5F + light;

        u[WARP][0] = warp;
        u[WARP][1] = warp * (0.041F / 0.031F) * (4.0F / 3.0F) * SCREEN_H / width;
        u[LOOK][0] = hard;
        u[LOOK][1] = 1.0F - mask;
        u[LOOK][2] = 1.0F + mask;
        u[LOOK][3] = boost * boost * lines_mean(lottes_scan, -8.0F) / lines_mean(lottes_scan, hard);
        break;
    }
    case FILTER_SHARP: {
        /* SCANLINES_STRENGTH 0 to 1, BEAM_MIN_WIDTH 0.86, BEAM_MAX_WIDTH 1, COLOR_BOOST 1.25 at 50 (its defaults),
         * MASK_INTENSITY 0 to 1 */
        const float strength = 4.0F * scan;

        u[LOOK][0] = strength;
        u[LOOK][1] = 0.86F;
        u[LOOK][2] = 1.0F;
        u[LOOK][3] = 1.25F * (0.5F + light) * lines_mean(hyllian_beam, 4.0F * 0.58F) / lines_mean(hyllian_beam, strength);
        u[MORE][0] = 1.0F - mask;
        break;
    }
    default:
        break;
    }
}

void filter_present(float x, float width, const struct filter_choice *c)
{
    SceGxmContext *context = vita2d_get_context();
    const float x0 = x / (SCREEN_W / 2.0F) - 1.0F, x1 = (x + width) / (SCREEN_W / 2.0F) - 1.0F;
    float u[UNIFORMS][4];
    struct corner *v;
    void *buffer;
    int f;

    if (!c) {
        c = &now;
    }
    f = c->filter;
    if (!ready || f <= FILTER_OFF || f >= FILTERS || !fragment_program[f]) {
        return;
    }
    v = corners + (corner_at++ % SLOTS) * 4;
    sceGxmSetViewport(context, SCREEN_W / 2.0F, SCREEN_W / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(context, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
    sceGxmSetCullMode(context, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(context, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(context, SCE_GXM_DEPTH_WRITE_DISABLED);
    if (width < SCREEN_W) { /* the bars */
        vita2d_set_clear_color(0xff000000U);
        vita2d_clear_screen();
    }
    /* uv: 0 to 1 across the picture's rectangle. its u is the picture's at area.x + uv.x * area.y, so at no warp a
     * pixel's middle, p + 0.5, falls on texel p's */
    v[0] = (struct corner){x0, 1.0F, 0.0F, 0.0F};
    v[1] = (struct corner){x1, 1.0F, 1.0F, 0.0F};
    v[2] = (struct corner){x0, -1.0F, 0.0F, 1.0F};
    v[3] = (struct corner){x1, -1.0F, 1.0F, 1.0F};
    tuned(c, x, width, u);
    sceGxmSetVertexProgram(context, vertex_program);
    sceGxmSetFragmentProgram(context, fragment_program[f]);
    if (sceGxmReserveFragmentDefaultUniformBuffer(context, &buffer) >= 0) {
        for (int i = 0; i < UNIFORMS; i++) {
            if (uniform_at[f][i]) {
                sceGxmSetUniformDataF(buffer, uniform_at[f][i], 0, 4, u[i]);
            }
        }
    }
    sceGxmSetFragmentTexture(context, 0, &picture.gxm_tex);
    sceGxmSetVertexStream(context, 0, v);
    sceGxmDraw(context, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, vita2d_get_linear_indices(), 4);
}

vita2d_texture *filter_picture(void)
{
    return ready ? &picture : NULL;
}
