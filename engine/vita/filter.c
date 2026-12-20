/* the screen filter's drawing on the Vita: see filter.h. the offscreen picture is 960 by 544, as the screen: gxm.c draws
 * into it with the viewport, region clip and states it gives vita2d's frame, so the picture there is the same, bars and
 * all. its depth/stencil surface is made as vita2d makes its frame's: S8D24, tiled, a depth and a stencil buffer of four
 * bytes a sample, cleared at each scene's start as that one is.
 *
 * this far the one shader copies the picture (pass-through), texel for pixel */
#include "filter.h"
#include "gxm.h"

#include <malloc.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitashark.h>

#define SCREEN_W 960
#define SCREEN_H 544
#define CDRAM_ROUND(n) (((n) + 0x3ffffU) & ~0x3ffffU)
#define SLOTS 64 /* quads' corners, each picture's in turn: far more than the GPU may still read */

static const char vertex_source[] =
    "void main(float2 at, float2 uv, out float4 pos : POSITION, out float2 tc : TEXCOORD0) {\n"
    "  pos = float4(at, 0.5f, 1.0f);\n"
    "  tc = uv;\n"
    "}\n";
/* pass-through: the picture as it is */
static const char fragment_source[] =
    "float4 main(float2 tc : TEXCOORD0, uniform sampler2D picture : TEXUNIT0) : COLOR {\n"
    "  return tex2D(picture, tc);\n"
    "}\n";

struct corner {
    float x, y, u, v;
};

static int ready, failed; /* failed: filter_init gave up, and stays given up */
static vita2d_texture picture; /* its texture, render target, colour and depth/stencil surfaces */
static SceGxmVertexProgram *vertex_program;
static SceGxmFragmentProgram *fragment_program;
static struct corner *corners;
static uint32_t corner_at;

/* filter_set's, which the draw thread takes up: seq is odd while it is written */
static struct filter_choice pending, now;
static volatile uint32_t pending_seq;
static uint32_t taken_seq;

/* what filter_init made so far, which a failure gives back */
static struct {
    void *block[4];
    SceGxmProgram *program[2];
    SceGxmShaderPatcherId id[2];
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

    if (fragment_program) {
        sceGxmShaderPatcherReleaseFragmentProgram(patcher, fragment_program);
    }
    if (vertex_program) {
        sceGxmShaderPatcherReleaseVertexProgram(patcher, vertex_program);
    }
    for (int i = 0; i < 2; i++) {
        if (made.id[i]) {
            sceGxmShaderPatcherUnregisterProgram(patcher, made.id[i]);
        }
        free(made.program[i]);
    }
    if (picture.gxm_rtgt) {
        sceGxmDestroyRenderTarget(picture.gxm_rtgt);
    }
    for (int i = 0; i < 4; i++) {
        memory_free(made.block[i]);
    }
    memset(&made, 0, sizeof made);
    memset(&picture, 0, sizeof picture);
    vertex_program = NULL;
    fragment_program = NULL;
    corners = NULL;
}

static SceGxmProgram *compiled(const char *source, shark_type type)
{
    uint32_t size = (uint32_t)strlen(source);
    SceGxmProgram *out = shark_compile_shader(source, &size, type), *copy = NULL;

    if (out && (copy = memalign(16, size))) {
        memcpy(copy, out, size);
    }
    shark_clear_output();
    return copy;
}

static const char *programs_make(void)
{
    SceGxmShaderPatcher *patcher = vita2d_get_shader_patcher();
    const SceGxmVertexStream stream = {sizeof(struct corner), SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    SceGxmVertexAttribute attributes[2];
    const SceGxmProgramParameter *at, *uv;

    made.program[0] = compiled(vertex_source, SHARK_VERTEX_SHADER);
    made.program[1] = compiled(fragment_source, SHARK_FRAGMENT_SHADER);
    if (!made.program[0] || !made.program[1]) {
        return "shader not compiled";
    }
    if (sceGxmShaderPatcherRegisterProgram(patcher, made.program[0], &made.id[0]) < 0 ||
        sceGxmShaderPatcherRegisterProgram(patcher, made.program[1], &made.id[1]) < 0) {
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
    if (sceGxmShaderPatcherCreateFragmentProgram(patcher, made.id[1], SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, NULL, made.program[0], &fragment_program) < 0) {
        fragment_program = NULL;
        return "no shader program";
    }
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
    /* texel for pixel: the nearest, never past the edge */
    sceGxmTextureSetMinFilter(&picture.gxm_tex, SCE_GXM_TEXTURE_FILTER_POINT);
    sceGxmTextureSetMagFilter(&picture.gxm_tex, SCE_GXM_TEXTURE_FILTER_POINT);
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
    return now.filter != FILTER_OFF && filter_init();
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

void filter_present(float x, float width, const struct filter_choice *c)
{
    SceGxmContext *context = vita2d_get_context();
    const float x0 = x / (SCREEN_W / 2.0F) - 1.0F, x1 = (x + width) / (SCREEN_W / 2.0F) - 1.0F;
    const float u0 = x / SCREEN_W, u1 = (x + width) / SCREEN_W;
    struct corner *v;

    (void)c; /* pass-through: no tuning */
    if (!ready) {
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
    /* a pixel's middle, p + 0.5, falls on texel p's: the same pixel as the offscreen one */
    v[0] = (struct corner){x0, 1.0F, u0, 0.0F};
    v[1] = (struct corner){x1, 1.0F, u1, 0.0F};
    v[2] = (struct corner){x0, -1.0F, u0, 1.0F};
    v[3] = (struct corner){x1, -1.0F, u1, 1.0F};
    sceGxmSetVertexProgram(context, vertex_program);
    sceGxmSetFragmentProgram(context, fragment_program);
    sceGxmSetFragmentTexture(context, 0, &picture.gxm_tex);
    sceGxmSetVertexStream(context, 0, v);
    sceGxmDraw(context, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, vita2d_get_linear_indices(), 4);
}

vita2d_texture *filter_picture(void)
{
    return ready ? &picture : NULL;
}
