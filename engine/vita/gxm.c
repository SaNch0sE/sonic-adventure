/* the picture. the rules of shading, fog, depth and blending are engine/pc/scene.cpp's and engine/pc/shaders'. the GPU
 * places and lights a model by its vertex shader; a mesh stays in video memory as long as the records name it.
 *
 * depth is 1/z, as the PowerVR compares it, and larger is nearer */
#include "gxm.h"
#include "order.h"

#include <arm_neon.h>
#include <malloc.h>
#include <math.h>
#include <psp2/gxm.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/display.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>
#include <vitashark.h>

#include "behind.h"
#include "cut.h"
#include "filter.h"
#include "fog.h"
#include "loose.h"
#include "native.h"
#include "../sa1/controls.h"
#include "hud_draw.h"
#include "../sa1/panel.h"
#include "../sa1/saves.h"
#include "../sa1/words.h"
#include "keyboard.h"
#include "scene.h"
#include "texels.h"

#define SCREEN_W 960
#define SCREEN_H 544
#define MESH_POOL (24U << 20)
#define FRAMES 4 /* pictures whose memory the GPU may still read */
#define FRAME_BYTES (2U << 20) /* each picture's own: fog, palettes, what the CPU places */
#define PALETTE_WORDS (SA_PALETTES * SA_PALETTE_ENTRIES * 2 + SA_UNLIT_OFFSETS)

unsigned long long gxm_waited;
volatile unsigned gxm_took;
int gxm_gpu_time;

static struct {
    uint32_t pictures, draws, sets, shaders, errors, palettes;
    uint32_t lights, sprites, strips, pink; /* the CPU's, and sets whose texture is lacking */
    uint32_t runs, sorted, pieces, cut, through, hiding, off, looked, tests, moved, shades, under;
    uint32_t made; /* textures made on core 1 */
    unsigned long long reading, swapping, making, drawing_ms, resting, behind;
    unsigned long long finishing; /* gxm_gpu_time's waits */
} told;

/* ---- shaders ---- */
/* the palettes come as a table in memory. under MANY a draw holds triangles of many meshsets, and each vertex names its
 * own's uniforms: they lie in the picture's memory, in the order of the enum below, at own * 64 bytes */
static const char vertex_source[] =
    "uniform float4 pal[6144] : BUFFER[1];\n"
    "#if MANY\n"
    "uniform float4 sets[131072] : BUFFER[2];\n"
    "void main(float3 at, float3 normal, float2 uv, float2 point,\n"
    "#else\n"
    "void main(float3 at, float3 normal, float2 uv, float point,\n"
    "  uniform float4 rx, uniform float4 ry, uniform float4 rz, uniform float4 nx, uniform float4 ny,\n"
    "  uniform float4 light, uniform float4 amb, uniform float4 rows, uniform float4 pal_mul, uniform float4 pal_add,\n"
    "  uniform float4 lit, uniform float4 ofs_mul,\n"
    "#endif\n"
    "  out float4 pos : POSITION, out float2 vt : TEXCOORD0, out float4 vc : TEXCOORD1, out float4 vo : TEXCOORD2,\n"
    "  out float2 vf : TEXCOORD3) {\n"
    "#if MANY\n"
    "  int o = int(point.y) * 4;\n"
    "  float ready = floor(point.x / 32768.0f);\n" /* CUT_LIT */
    "  point.x -= ready * 32768.0f;\n"
    "  float finer = floor(point.x / 4096.0f);\n" /* CUT_FINER_AT */
    "  point.x -= finer * 4096.0f;\n"
    "  uv *= exp2(-finer);\n"
    "  float alpha = point.x / 4095.0f;\n"
    "  point.x *= 1.0f - ready;\n"
    "  float4 rx = sets[o], ry = sets[o + 1], rz = sets[o + 2], nx = sets[o + 3], ny = sets[o + 4];\n"
    "  float4 light = sets[o + 5], amb = sets[o + 6], rows = sets[o + 7], pal_mul = sets[o + 8];\n"
    "  float4 pal_add = sets[o + 9], lit = sets[o + 10], ofs_mul = sets[o + 11];\n"
    "#endif\n"
    "  float4 p = float4(at, 1.0f);\n"
    "  float w = dot(rz, p);\n"
    "  pos = float4(dot(rx, p), dot(ry, p), 1.0f, w);\n"
    "  float d = dot(normal, light.xyz);\n"
    "  int e = int(floor(clamp(d * 127.5f + 127.5f, 0.0f, 255.0f))) * 2;\n"
    "  float4 base = pal[int(rows.x) + e];\n"
    "  int own = rows.z != 0.0f ? 4096 + int(point.x) : int(rows.y) + e + 1;\n"
    "  vo = pal[own] * ofs_mul;\n"
    "  float i = clamp(amb.x + max(amb.y * d, amb.z), 0.0f, 1.0f);\n"
    "  vc = base * pal_mul + lit * i + pal_add;\n"
    "#if MANY\n"
    "  vc.rgb = lerp(vc.rgb, floor(normal) / 4095.0f, ready);\n"
    "  vo = lerp(vo, float4(frac(normal) * 2.0f, alpha), ready);\n"
    "#endif\n"
    "  float2 env = float2(dot(nx.xyz, normal), dot(ny.xyz, normal)) * 0.5f + 0.5f;\n"
    "  vt = lerp(uv / 255.0f, env, light.w);\n"
    "  vf = float2(w * rows.w, 0.5f);\n"
    "}\n";
/* what loose.c places. its colors' bytes are blue, green, red, alpha */
static const char loose_source[] =
    "void main(float3 at, float2 uv, float4 base, float4 offset, uniform float nearer,\n"
    "  out float4 pos : POSITION, out float2 vt : TEXCOORD0, out float4 vc : TEXCOORD1, out float4 vo : TEXCOORD2,\n"
    "  out float2 vf : TEXCOORD3) {\n"
    "  pos = float4(at.xy, 1.0f, at.z);\n"
    "  vt = uv;\n"
    "  vf = float2(at.z * nearer, 0.5f);\n"
    "  vc = base.zyxw;\n"
    "  vo = offset.zyxw;\n"
    "}\n";
/* vf is the fog table's place, ready from the vertices: the GPU then looks before a pixel's program starts */
static const char fragment_source[] =
    "float4 main(float2 vt : TEXCOORD0, float4 vc : TEXCOORD1, float4 vo : TEXCOORD2, float2 vf : TEXCOORD3,\n"
    "  uniform sampler2D tex : TEXUNIT0, uniform sampler2D fogtab : TEXUNIT1,\n"
    "  uniform float4 fogcol) : COLOR {\n"
    "  float4 r = vc;\n"
    "#if TEXTURED\n  float4 t = tex2D(tex, vt);\n"
    "#if SOLID\n  t.a = 1.0f;\n#endif\n"
    "#if DECAL\n  r = t;\n#else\n  r = t * vc;\n#endif\n"
    "#if OFFSET\n  r.rgb = saturate(r.rgb + vo.rgb);\n#endif\n"
    "#endif\n"
    "#if CUT\n  if (r.a < 0.996f) discard;\n#endif\n"
    "#if FOG == 0 || FOG == 3\n"
    "  float f = tex2D(fogtab, vf).r;\n" /* fog.h */
    "#endif\n"
    "#if FOG == 0\n  r.rgb = lerp(r.rgb, fogcol.rgb, f);\n"
    "#elif FOG == 1\n  r.rgb = lerp(r.rgb, fogcol.rgb, vo.a);\n"
    "#elif FOG == 3\n  r = float4(fogcol.rgb, f);\n"
    "#endif\n"
    "  return r;\n"
    "}\n";

enum { KEY_TEXTURE = 1, KEY_SOLID = 2, KEY_DECAL = 4, KEY_OFFSET = 8, KEY_FOG = 4 /* its shift */, KEY_CUT = 64, KEYS = 128 };
struct fragment {
    const SceGxmProgram *program;
    SceGxmShaderPatcherId id;
    const SceGxmProgramParameter *color;
    SceGxmFragmentProgram *blend[3][65]; /* under each vertex program, by the two factors; 64: none */
    int state; /* 0 not made, 1 ready, 2 failed */
    void *uniforms; /* this picture's, once a draw needs them */
};
static struct fragment fragments[KEYS];
enum { RX, RY, RZ, NX, NY, LIGHT, AMB, ROWS_OF, PAL_MUL, PAL_ADD, LIT, OFS_MUL, UNIFORMS };
static const char *const uniform_names[UNIFORMS] = {"rx", "ry", "rz", "nx", "ny", "light", "amb", "rows", "pal_mul",
                                                    "pal_add", "lit", "ofs_mul"};
static uint32_t uniform_at[UNIFORMS]; /* the place in the shader's uniforms, in floats */
#define UNIFORM_FLOATS 96
enum { MODELS, LOOSE, MANY, VERTEX_PROGRAMS }; /* the vertex programs */
static const SceGxmProgram *vertex_gxp[VERTEX_PROGRAMS];
static SceGxmVertexProgram *vertex_program[VERTEX_PROGRAMS];

static void shark_says(const char *text, shark_log_level level, int line)
{
    if (level != SHARK_LOG_INFO) {
        fprintf(stderr, "shader: line %d: %s\n", line, text);
    }
}

/* a program made once is kept on the card, since making one takes 0.1 s: a mark of the sources, the screen filters' too,
 * then each one's key, size and bytes. keys from KEYS are the vertex programs, and the GXM_OTHER_PROGRAMS after
 * them gxm_program's */
#define KEPT "ux0:data/sonicadventure/shaders.bin"
#define KEPT_KEYS (KEYS + VERTEX_PROGRAMS + GXM_OTHER_PROGRAMS)
static const SceGxmProgram *kept[KEPT_KEYS];

static uint32_t source_mark(void)
{
    uint32_t mark = 2166136261U;

    for (const char *c = vertex_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    for (const char *c = loose_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    for (const char *c = fragment_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    return filter_source_mark(mark);
}

static void kept_read(void)
{
    FILE *file = fopen(KEPT, "rb");
    uint32_t mark = 0, head[2];
    int bad;

    if (!file) {
        return;
    }
    bad = fread(&mark, 4, 1, file) != 1 || mark != source_mark();
    while (!bad && fread(head, 4, 2, file) == 2) {
        SceGxmProgram *p = NULL;

        bad = head[0] >= KEPT_KEYS || head[1] < 64 || head[1] > 0x10000 || !(p = memalign(16, head[1])) ||
              fread(p, 1, head[1], file) != head[1] || sceGxmProgramCheck(p) < 0;
        if (!bad) {
            kept[head[0]] = p;
        }
    }
    fclose(file);
    if (bad) {
        remove(KEPT);
    }
}

static const SceGxmProgram *program_of(uint32_t key, const char *source, shark_type type)
{
    uint32_t size = (uint32_t)strlen(source), head[2], mark = source_mark();
    SceGxmProgram *made, *copy = NULL;
    FILE *file;

    if (kept[key]) {
        return kept[key];
    }
    made = shark_compile_shader(source, &size, type);
    if (made && (copy = memalign(16, size))) {
        memcpy(copy, made, size);
    }
    shark_clear_output();
    if (!copy) {
        told.errors++;
        fprintf(stderr, "shader: %u not compiled\n", (unsigned)key);
        return NULL;
    }
    if ((file = fopen(KEPT, "ab"))) {
        fseek(file, 0, SEEK_END);
        if (ftell(file) == 0) {
            fwrite(&mark, 4, 1, file);
        }
        head[0] = key;
        head[1] = size;
        fwrite(head, 4, 2, file);
        fwrite(copy, 1, size, file);
        fclose(file);
    }
    return copy;
}

const SceGxmProgram *gxm_program(uint32_t slot, const char *source, int fragment)
{
    return slot < GXM_OTHER_PROGRAMS ? program_of(KEYS + VERTEX_PROGRAMS + slot, source, fragment ? SHARK_FRAGMENT_SHADER : SHARK_VERTEX_SHADER)
                                     : NULL;
}

static struct fragment *fragment_of(uint32_t key)
{
    struct fragment *f = &fragments[key];
    static char source[2400];

    if (f->state) {
        return f->state == 1 ? f : NULL;
    }
    f->state = 2;
    snprintf(source, sizeof source, "#define TEXTURED %d\n#define SOLID %d\n#define DECAL %d\n#define OFFSET %d\n#define FOG %u\n#define CUT %d\n%s",
             (key & KEY_TEXTURE) != 0, (key & KEY_SOLID) != 0, (key & KEY_DECAL) != 0, (key & KEY_OFFSET) != 0,
             (unsigned)(key >> KEY_FOG & 3U), (key & KEY_CUT) != 0, fragment_source);
    f->program = program_of(key, source, SHARK_FRAGMENT_SHADER);
    if (!f->program || sceGxmShaderPatcherRegisterProgram(vita2d_get_shader_patcher(), f->program, &f->id) < 0) {
        return NULL;
    }
    f->color = sceGxmProgramFindParameterByName(f->program, "fogcol");
    f->state = 1;
    told.shaders++;
    return f;
}

static SceGxmFragmentProgram *blended(struct fragment *f, int under, int blend, uint32_t src, uint32_t dst)
{
    static const uint8_t from[8] = {SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_DST_COLOR,
        SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR, SCE_GXM_BLEND_FACTOR_SRC_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        SCE_GXM_BLEND_FACTOR_DST_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
    static const uint8_t onto[8] = {SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_SRC_COLOR,
        SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, SCE_GXM_BLEND_FACTOR_SRC_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        SCE_GXM_BLEND_FACTOR_DST_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
    uint32_t at = blend ? (src & 7) << 3 | (dst & 7) : 64;
    SceGxmBlendInfo how;

    if (f->blend[under][at]) {
        return f->blend[under][at];
    }
    memset(&how, 0, sizeof how);
    how.colorMask = SCE_GXM_COLOR_MASK_ALL;
    how.colorFunc = how.alphaFunc = SCE_GXM_BLEND_FUNC_ADD;
    how.colorSrc = how.alphaSrc = from[src & 7];
    how.colorDst = how.alphaDst = onto[dst & 7];
    if (sceGxmShaderPatcherCreateFragmentProgram(vita2d_get_shader_patcher(), f->id, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, blend ? &how : NULL, vertex_gxp[under],
                                                 &f->blend[under][at]) < 0) {
        told.errors++;
    }
    return f->blend[under][at];
}

/* ---- memory the GPU reads ---- */
static SceClibMspace mesh_pool;
static uint8_t *frame_memory[FRAMES];
static uint32_t frame_used;
static uint32_t frame; /* the pictures drawn, whose low bits pick the memory */

void *gxm_memory(const char *name, uint32_t type, uint32_t size, int writable)
{
    void *at = NULL;
    int block = sceKernelAllocMemBlock(name, (SceKernelMemBlockType)type, size, NULL);

    if (block < 0 || sceKernelGetMemBlockBase(block, &at) < 0 ||
        sceGxmMapMemory(at, size, writable ? SCE_GXM_MEMORY_ATTRIB_RW : SCE_GXM_MEMORY_ATTRIB_READ) < 0) {
        fprintf(stderr, "gxm: no memory for %s: %#x\n", name, (unsigned)block);
        return NULL;
    }
    return at;
}

static void *gpu_memory(const char *name, SceKernelMemBlockType type, uint32_t size)
{
    return gxm_memory(name, type, size, 0);
}

static void *frame_room(uint32_t bytes)
{
    void *at = frame_memory[frame % FRAMES] + frame_used;

    if (frame_used + bytes > FRAME_BYTES) {
        told.errors++;
        return NULL;
    }
    frame_used += (bytes + 63) & ~63U;
    return at;
}

/* what the records let go, which the GPU may still read for FRAMES pictures */
struct gone {
    struct gone *next;
    void *mesh;
    struct gxm_texture *texture;
};
static struct gone *leaving[FRAMES];

static void leave(void *mesh, struct gxm_texture *texture)
{
    struct gone *g = malloc(sizeof *g);

    if (!g) {
        abort();
    }
    *g = (struct gone){leaving[frame % FRAMES], mesh, texture};
    leaving[frame % FRAMES] = g;
}

static void leave_now(uint32_t which)
{
    while (leaving[which]) {
        struct gone *g = leaving[which];

        leaving[which] = g->next;
        if (g->mesh) {
            sceClibMspaceFree(mesh_pool, g->mesh);
        }
        textures_drop(g->texture);
        free(g);
    }
}

static void *mesh_room(size_t bytes)
{
    return sceClibMspaceMemalign(mesh_pool, 16, bytes ? bytes : 16);
}

/* what the CPU reads of a mesh, made when it first does: video memory is slow to read. three more vertices than the mesh's
 * may be read, and mean nothing */
struct mesh_copy {
    struct scene_vertex *vertices;
    uint16_t *indices;
};

static const struct mesh_copy *copy_of(struct scene_mesh *mesh)
{
    struct mesh_copy *copy = mesh->held;

    if (copy) {
        return copy;
    }
    copy = calloc(1, sizeof *copy);
    if (!copy || !(copy->vertices = malloc((mesh->vertex_count + 3) * sizeof *copy->vertices)) ||
        !(copy->indices = malloc(mesh->index_count * 2 + 1))) {
        abort();
    }
    memcpy(copy->vertices, mesh->vertices, mesh->vertex_count * sizeof *copy->vertices);
    memcpy(copy->indices, mesh->indices, mesh->index_count * 2);
    mesh->held = copy;
    return copy;
}

/* where the corners of the blend list's triangles lie: a meshset's vertices, or the corners a cut made */
#define LAID 4096
#define LAID_POINTS 16384
#define LAID_LOOSE 0xffffU /* of loose.c's: they lie in points_placed */
#define LAID_NONE 0xfffeU /* no room to keep them, or the screen's own */
static struct laid {
    uint32_t first, vertices;
    const struct scene_vertex *from; /* a meshset's, or null */
    float rows[3][4]; /* a meshset's: where the GPU sees it */
    uint32_t point; /* a cut's: its first among laid_points */
    int shadow;
} laid[LAID];
static uint32_t laid_count, laid_point_count;
static float laid_points[LAID_POINTS][3];

static void mesh_gone(struct scene_mesh *mesh)
{
    struct mesh_copy *copy = mesh->held;

    if (copy) {
        for (uint32_t i = 0; i < laid_count; i++) {
            if (laid[i].from >= copy->vertices && laid[i].from < copy->vertices + mesh->vertex_count) {
                laid[i].vertices = 0; /* drawn in this picture, and let go before its end */
            }
        }
        free(copy->vertices);
        free(copy->indices);
        free(copy);
        mesh->held = NULL;
    }
    leave(mesh->vertices, NULL);
}

/* ---- the textures the records name, by id ---- */
#define NAMED 32768 /* the ids of textures rise with the loads; their low bits find them */
static struct {
    uint32_t id; /* + 1 */
    struct gxm_texture *texture;
    uint8_t *texels; /* of one made in memory, until a draw needs it */
    uint32_t bytes;
} named[NAMED];

static uint32_t named_at(uint32_t id)
{
    uint32_t at = id % NAMED;

    for (uint32_t i = 0; i < NAMED && named[at].id && named[at].id != id + 1; i++) {
        at = (at + 1) % NAMED;
    }
    return at;
}

static void on_texture(const sa_cap_texture *t)
{
    uint32_t at = named_at(t->texture);

    named[at].id = t->texture + 1;
    named[at].texture = textures_from_record(t->file);
}

static void on_texels(uint32_t id, const uint8_t *bytes, uint32_t count)
{
    uint32_t at = named_at(id);
    uint8_t *more = named[at].id ? realloc(named[at].texels, named[at].bytes + count) : NULL;

    if (more) {
        memcpy(more + named[at].bytes, bytes, count);
        named[at].texels = more;
        named[at].bytes += count;
    }
}

static void on_texture_gone(uint32_t id)
{
    uint32_t at = named_at(id);

    if (named[at].id) {
        leave(NULL, named[at].texture);
        free(named[at].texels);
        memset(&named[at], 0, sizeof named[at]);
        /* those behind it that a search would now stop short of move up */
        for (uint32_t next = (at + 1) % NAMED; named[next].id; next = (next + 1) % NAMED) {
            uint32_t home = (named[next].id - 1) % NAMED;

            if ((next - home) % NAMED >= (next - at) % NAMED) {
                named[at] = named[next];
                memset(&named[next], 0, sizeof named[next]);
                at = next;
            }
        }
    }
}

static struct gxm_texture *texture_of(uint32_t id)
{
    uint32_t at = named_at(id);

    if (named[at].id != id + 1) {
        return NULL;
    }
    if (!named[at].texture && named[at].texels) {
        unsigned long long before = sceKernelGetSystemTimeWide();

        named[at].texture = textures_make(named[at].texels, named[at].bytes);
        told.making += sceKernelGetSystemTimeWide() - before;
        told.made++;
        free(named[at].texels);
        named[at].texels = NULL;
    }
    return named[at].texture;
}

/* 0 where m's texture is lacking */
static int texture_make(const sa_cap_material *m, SceGxmTexture *out, uint32_t *format_out)
{
    static const SceGxmTextureFormat formats[] = {SCE_GXM_TEXTURE_FORMAT_U1U5U5U5_ARGB, SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB,
                                                  SCE_GXM_TEXTURE_FORMAT_U4U4U4U4_ARGB, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB};
    /* the level's number scaled by D adjust, in quarters: 31 + 8 * log2(n / 4), and 0 as 4 */
    static const uint8_t bias[16] = {31, 15, 23, 28, 31, 34, 36, 37, 39, 40, 42, 43, 44, 45, 45, 46};
    const struct gxm_texture *texture = texture_of(m->texture);
    uint32_t width, height, format, levels, linear;
    SceGxmTextureFilter filter = m->filter ? SCE_GXM_TEXTURE_FILTER_LINEAR : SCE_GXM_TEXTURE_FILTER_POINT;
    const void *at;
    SceGxmTexture t;

    if (!texture) {
        told.pink++;
        return 0;
    }
    at = textures_texels(texture, &width, &height, &format, &levels, &linear);
    *format_out = format;
    if (linear) {
        sceGxmTextureInitLinear(&t, at, formats[format], linear, height, 0);
    } else {
        sceGxmTextureInitSwizzled(&t, at, formats[format], width, height, levels);
    }
    sceGxmTextureSetMinFilter(&t, filter);
    sceGxmTextureSetMagFilter(&t, filter);
    if (levels > 1) {
        sceGxmTextureSetMipFilter(&t, m->filter == SA_FILTER_TRILINEAR ? SCE_GXM_TEXTURE_MIP_FILTER_ENABLED
                                                                      : SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
        sceGxmTextureSetLodBias(&t, bias[m->mip_bias & 15]);
    }
    sceGxmTextureSetUAddrMode(&t, linear || m->flags & SA_MAT_CLAMP_U ? SCE_GXM_TEXTURE_ADDR_CLAMP
                                  : m->flags & SA_MAT_FLIP_U          ? SCE_GXM_TEXTURE_ADDR_MIRROR
                                                                      : SCE_GXM_TEXTURE_ADDR_REPEAT);
    sceGxmTextureSetVAddrMode(&t, linear || m->flags & SA_MAT_CLAMP_V ? SCE_GXM_TEXTURE_ADDR_CLAMP
                                  : m->flags & SA_MAT_FLIP_V          ? SCE_GXM_TEXTURE_ADDR_MIRROR
                                                                      : SCE_GXM_TEXTURE_ADDR_REPEAT);
    *out = t;
    return 1;
}

/* ---- a picture ---- */
static uint32_t palette_words[PALETTE_WORDS];
static int palettes_new, drawing;
static unsigned long long began; /* when its draws did. a clock read for each took 3 ms of a picture of 800 */
/* this picture goes to the screen filter's offscreen picture (filter.h), as wide as picture_width */
static int filtered;
static float picture_width;
static float fog_color[4], fog_nearer; /* 1 over the farthest distance the fog table has */
static SceGxmTexture fog_texture;
static uint8_t fog_entries[128], fog_steps[FOG_STEPS]; /* the game's table, and what fog.c made of it */
static int fog_made;
static const SceGxmProgramParameter *loose_nearer; /* fog_nearer, as loose_source takes it */
static void *loose_uniforms; /* this picture's */
static const float *palette_table; /* the last palettes', four floats a word */
/* the tables of the palettes. one lasts until no picture the GPU may still read has it, and the game rarely changes them,
 * so most pictures make none */
#define TABLES (FRAMES + 2)
static struct {
    float *at;
    uint32_t used; /* the last picture that had it, + 1 */
} tables[TABLES];
static int table_now = -1;

/* what the GPU is set to for a draw */
struct look {
    SceGxmFragmentProgram *program; /* null where it can't be drawn */
    void *uniforms;
    SceGxmTexture texture;
    uint8_t textured, cull, lying, write, under, format; /* lying: SA_MAT_LYING, 2 where SA_SHADE_LYING_BOTH is too. under: its vertex program. format: its texture's, TEXELS_* */
    uint32_t depth;
    const float *palettes; /* MANY's */
};
static void *uniforms_last; /* this picture's last */
/* what it is set to now, so that a draw sets what differs */
static struct {
    const struct look *look; /* null at the picture's start */
    const SceGxmTexture *texture;
    const void *stream, *palettes, *uniforms;
} now;
/* what loose.c placed: its corners, and the runs of the opaque */
#define POINTS 36000
#define RUNS 2048
static struct loose_vertex points_placed[POINTS];
static uint32_t points_count;
/* this picture's looks, each made when a draw first has it. a scene of 850 models has some 150 */
#define LOOKS 2048
#define LOOK_PLACES 4096 /* a power of two */
static struct kept_look {
    uint32_t key[4];
    struct look look;
    int32_t solid_first, solid_last; /* of solids, -1 for none */
    uint32_t solid_count; /* their indices */
    int adds; /* it adds to what it covers */
} looks[LOOKS];
static uint16_t look_places[LOOK_PLACES]; /* + 1, by the key */
static uint32_t look_count;
/* the triangles whose solid pixels are drawn first (solid_first): a stretch of solid_index for each meshset */
#define SOLIDS 4096
#define SOLID_INDICES 65536
static struct solid {
    uint32_t first, count;
    int32_t next; /* in its look */
} solids[SOLIDS];
static uint16_t solid_index[SOLID_INDICES];
static uint32_t solid_count, solid_used;
static struct run {
    uint32_t first, count, look;
} runs[RUNS];
static uint32_t run_count;
/* the blend list's triangles, sorted as they are drawn: from the farthest, and as given where two are as far. the screen's
 * own sort by their depth too, as the PowerVR sorts each pixel and the PC's resolve does: a far 2D backdrop drawn last
 * would cover the see-through triangles in front of it, as Tails' windshield and the propeller's blur before the sky.
 * a model's triangle lies in the picture's memory, whose every 32 bytes an index of 16 bits reaches, and one of loose.c's
 * among its points. SCREEN marks the screen's own */
#define SCREEN 0x80000000U
#define ITEMS 24000
static struct item {
    uint16_t look, index[3];
    int16_t box[4]; /* where it lies on the screen: left, top, right, bottom */
    float low, high; /* its nearest and farthest depths */
    int32_t next; /* in its batch */
    uint16_t laid; /* where its corners are */
    uint8_t solid; /* its solid pixels are drawn first (solid_first) */
} items[ITEMS];
static struct order_place places[ITEMS], places_other[ITEMS]; /* each item's depth and its number; none takes SCREEN */
static uint8_t item_sizes[ITEMS]; /* behind_count's */
static uint32_t item_count;
/* the picture's shadows (SA_DRAW_SHADOW): each one's corners as the GPU sees them, where it lies on the screen, and the
 * farthest place its triangles take in the blend list */
#define SHADES 64
#define SHADE_CORNERS 8
static struct shade {
    float at[SHADE_CORNERS][3], z;
    uint32_t corners;
    int16_t box[4];
} shades[SHADES];
static uint32_t shade_count;
/* the large flat see-through sets of this picture and of the last (cut_sheet). the game draws a sea after what goes through
 * it, so a picture's triangles are cut where the last one's lay */
static struct cut_sheet sheets[CUT_SHEETS], sheets_last[CUT_SHEETS];
static uint32_t sheet_count, sheet_last_count;
/* triangles drawn by one call. a triangle joins an earlier batch of its look where nothing between them touches it */
#define BATCHES 8192
#define BACK 32 /* how many batches it looks back over */
static struct batch {
    uint32_t look, count;
    int16_t box[4];
    int32_t first, last;
} batches[BATCHES];

/* at is three corners in the clip space: x, y and w */
static void item_put(float z, uint32_t look, uint32_t screen, uint32_t first, const float at[3][3])
{
    float low[2] = {1e9F, 1e9F}, high[2] = {-1e9F, -1e9F};
    struct item *item = &items[item_count];

    if (item_count == ITEMS) {
        told.errors++;
        return;
    }
    for (int i = 0; i < 3; i++) {
        if (at[i][2] < 1.0F) {
            /* it goes through the GPU's near plane, so it may reach anywhere */
            low[0] = low[1] = -1000.0F;
            high[0] = high[1] = 1000.0F;
            break;
        }
        float over = 1.0F / at[i][2], x = at[i][0] * over * 363.0F, y = at[i][1] * over * 272.0F;

        low[0] = x < low[0] ? x : low[0];
        low[1] = y < low[1] ? y : low[1];
        high[0] = x > high[0] ? x : high[0];
        high[1] = y > high[1] ? y : high[1];
    }
    if (low[0] > 364.0F || high[0] < -364.0F || low[1] > 273.0F || high[1] < -273.0F) {
        return; /* off the screen */
    }
    for (int j = 0; j < 2; j++) {
        item->box[j] = (int16_t)((low[j] > -1000.0F ? low[j] : -1000.0F) - 2.0F);
        item->box[j + 2] = (int16_t)((high[j] < 1000.0F ? high[j] : 1000.0F) + 2.0F);
    }
    item->look = (uint16_t)look;
    item->low = fminf(at[0][2], fminf(at[1][2], at[2][2]));
    item->high = fmaxf(at[0][2], fmaxf(at[1][2], at[2][2]));
    item->laid = screen ? LAID_NONE : LAID_LOOSE;
    item->solid = 0;
    for (uint32_t i = 0; i < 3; i++) {
        item->index[i] = (uint16_t)(first + i);
    }
    places[item_count] = (struct order_place){.z = z, .item = item_count | screen};
    item_count++;
}

static void background(uint32_t color);

static void color_of(float out[4], uint32_t argb)
{
    out[0] = (float)(argb >> 16 & 255) / 255.0F;
    out[1] = (float)(argb >> 8 & 255) / 255.0F;
    out[2] = (float)(argb & 255) / 255.0F;
    out[3] = (float)(argb >> 24) / 255.0F;
}

static void on_palettes(const uint32_t *words)
{
    memcpy(palette_words, words, sizeof palette_words);
    palettes_new = 1;
}

/* a table no picture still reads, or this picture's memory where the game changes them many times in one */
static float *table_room(void)
{
    for (int i = 0; i < TABLES; i++) {
        if (tables[i].at && (!tables[i].used || frame + 1 - tables[i].used >= FRAMES)) {
            tables[i].used = frame + 1;
            table_now = i;
            return tables[i].at;
        }
    }
    table_now = -1;
    return frame_room(PALETTE_WORDS * 4 * sizeof(float));
}

static void palettes_ready(void)
{
    const uint8x16_t order = {2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15};
    float *at;

    if (!palettes_new || !(at = table_room())) {
        return;
    }
    palette_table = at;
    for (uint32_t i = 0; i < PALETTE_WORDS; i += 4, at += 16) {
        uint8x16_t argb = vld1q_u8((const uint8_t *)&palette_words[i]);
        uint8x16_t rgba = vcombine_u8(vtbl2_u8((uint8x8x2_t){{vget_low_u8(argb), vget_high_u8(argb)}}, vget_low_u8(order)),
                                      vtbl2_u8((uint8x8x2_t){{vget_low_u8(argb), vget_high_u8(argb)}}, vget_high_u8(order)));
        uint16x8_t low = vmovl_u8(vget_low_u8(rgba)), high = vmovl_u8(vget_high_u8(rgba));
        const float byte = 1.0F / 255.0F;

        vst1q_f32(at, vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(vget_low_u16(low))), byte));
        vst1q_f32(at + 4, vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(vget_high_u16(low))), byte));
        vst1q_f32(at + 8, vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(vget_low_u16(high))), byte));
        vst1q_f32(at + 12, vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(vget_high_u16(high))), byte));
    }
    palettes_new = 0;
    told.palettes++;
}

static void on_picture(const sa_cap_picture *p)
{
    /* a 16:9 picture fills the screen. the Vita's 960 by 544 is 0.7% narrower than 16:9 */
    const float width = p->flags & SA_PICTURE_WIDE ? (float)SCREEN_W : SCREEN_H * 4.0F / 3.0F;
    SceGxmContext *c;
    uint8_t *table, entries[128];

    frame_used = 0;
    behind_clear();
    run_count = look_count = item_count = points_count = solid_count = solid_used = 0;
    laid_count = laid_point_count = shade_count = 0;
    memcpy(sheets_last, sheets, sheet_count * sizeof *sheets);
    sheet_last_count = sheet_count;
    sheet_count = 0;
    memset(look_places, 0, sizeof look_places);
    memset(&now, 0, sizeof now);
    uniforms_last = NULL;
    for (int i = 0; i < KEYS; i++) {
        fragments[i].uniforms = NULL;
    }
    if (table_now >= 0) {
        tables[table_now].used = frame + 1;
    } else {
        palettes_new = 1; /* the last picture's memory held them */
    }
    vita2d_set_clear_color(0xff000000U); /* the bars; background() fills the picture */
    if ((filtered = filter_active())) {
        filter_begin();
    } else {
        vita2d_start_drawing();
    }
    vita2d_clear_screen();
    picture_width = width;
    drawing = 1;
    c = vita2d_get_context();
    for (int i = 0; i < 128; i++) {
        entries[i] = (uint8_t)(p->fog_table[i] >> 8);
    }
    if (!fog_made || memcmp(entries, fog_entries, sizeof entries) != 0) {
        memcpy(fog_entries, entries, sizeof entries);
        fog_by_distance(fog_entries, fog_steps);
        fog_made = 1;
    }
    if ((table = frame_room(FOG_STEPS))) {
        memcpy(table, fog_steps, FOG_STEPS);
    }
    sceGxmTextureInitLinear(&fog_texture, table, SCE_GXM_TEXTURE_FORMAT_U8_RRRR, FOG_STEPS, 1, 0);
    sceGxmTextureSetMinFilter(&fog_texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&fog_texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&fog_texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&fog_texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    color_of(fog_color, p->fog);
    fog_nearer = p->fog_density > 0 ? 1.0F / p->fog_density : 1e6F;
    if ((loose_uniforms = frame_room(sceGxmProgramGetDefaultUniformBufferSize(vertex_gxp[LOOSE])))) {
        sceGxmSetUniformDataF(loose_uniforms, loose_nearer, 0, 1, &fog_nearer);
    }
    /* 4:3 or 16:9 in the middle */
    sceGxmSetViewport(c, SCREEN_W / 2.0F, width / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(c, SCE_GXM_REGION_CLIP_OUTSIDE, (unsigned)((SCREEN_W - width) / 2), 0,
                        (unsigned)((SCREEN_W + width) / 2) - 1, SCREEN_H - 1);
    sceGxmSetFrontStencilFunc(c, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                              SCE_GXM_STENCIL_OP_KEEP, 0, 0);
    sceGxmSetBackStencilFunc(c, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                             SCE_GXM_STENCIL_OP_KEEP, 0, 0);
    sceGxmSetFragmentTexture(c, 1, &fog_texture);
    sceGxmSetVertexUniformBuffer(c, 2, frame_memory[frame % FRAMES]);
    background(p->clear);
    began = sceKernelGetSystemTimeWide();
}

/* as: the shade's flags. cut: the solid pixels alone of a see-through material, drawn as the opaque are: see solid_first */
static struct look look_cut(const sa_cap_material *m, int under, uint32_t fog, uint32_t depth, uint32_t as, int cut)
{
    static const uint32_t depths[8] = {SCE_GXM_DEPTH_FUNC_NEVER, SCE_GXM_DEPTH_FUNC_LESS, SCE_GXM_DEPTH_FUNC_EQUAL,
        SCE_GXM_DEPTH_FUNC_LESS_EQUAL, SCE_GXM_DEPTH_FUNC_GREATER, SCE_GXM_DEPTH_FUNC_NOT_EQUAL,
        SCE_GXM_DEPTH_FUNC_GREATER_EQUAL, SCE_GXM_DEPTH_FUNC_ALWAYS};
    int blend = (m->flags & SA_MAT_BLEND) != 0 && !cut;
    struct fragment *f;
    struct look look;

    memset(&look, 0, sizeof look);
    look.under = (uint8_t)under;
    if (m->flags & SA_MAT_TEXTURE) {
        uint32_t format = TEXELS_565;

        look.textured = (uint8_t)texture_make(m, &look.texture, &format);
        look.format = (uint8_t)format;
    }
    f = fragment_of((look.textured ? KEY_TEXTURE : 0) | (blend || cut ? 0 : KEY_SOLID) | (m->flags & SA_MAT_DECAL ? KEY_DECAL : 0) |
                    (m->flags & SA_MAT_OFFSET ? KEY_OFFSET : 0) | (fog & 3U) << KEY_FOG | (cut ? KEY_CUT : 0));
    look.program = f ? blended(f, under, blend, m->src, m->dst) : NULL;
    if (f && f->color) {
        if (!f->uniforms && (f->uniforms = frame_room(sceGxmProgramGetDefaultUniformBufferSize(f->program)))) {
            sceGxmSetUniformDataF(f->uniforms, f->color, 0, 4, fog_color);
        }
        look.uniforms = f->uniforms;
    }
    look.cull = (m->flags & SA_MAT_CULL) != 0;
    look.lying = m->flags & SA_MAT_LYING ? (as & SA_SHADE_LYING_BOTH ? 2 : 1) : 0;
    look.depth = blend ? SCE_GXM_DEPTH_FUNC_GREATER_EQUAL : depths[depth & 7];
    look.depth = cut ? SCE_GXM_DEPTH_FUNC_GREATER_EQUAL : look.depth;
    look.write = !blend && !(as & SA_SHADE_NO_DEPTH_WRITE);
    return look;
}

/* the place among looks of what m draws as under a vertex program. cut as look_cut's */
static uint32_t look_at(const sa_cap_material *m, int under, uint32_t fog, uint32_t depth, uint32_t as, int cut)
{
    /* what look_cut reads of m, and no more: others of its flags are the vertex shader's */
    const uint32_t flags = m->flags & (SA_MAT_TEXTURE | SA_MAT_BLEND | SA_MAT_DECAL | SA_MAT_OFFSET | SA_MAT_CULL | SA_MAT_CLAMP_U |
                                       SA_MAT_CLAMP_V | SA_MAT_FLIP_U | SA_MAT_FLIP_V | SA_MAT_LYING);
    const uint32_t key[4] = {m->texture, flags | (uint32_t)m->filter << 16 | (uint32_t)m->mip_bias << 24,
                             m->src | (uint32_t)m->dst << 8 | (fog & 0xff) << 16 | (depth & 0xff) << 24,
                             (uint32_t)under | (as & 3U) << 2 | (cut ? 16U : 0) | (under == MANY ? told.palettes << 5 : 0)};
    uint32_t at = key[0] * 0x9e3779b1U ^ key[1] * 0x85ebca6bU ^ key[2] * 0xc2b2ae35U ^ key[3] * 0x27d4eb2fU;

    for (at = (at ^ at >> 15) % LOOK_PLACES; look_places[at]; at = (at + 1) % LOOK_PLACES) {
        const uint32_t *k = looks[look_places[at] - 1].key;

        if (k[0] == key[0] && k[1] == key[1] && k[2] == key[2] && k[3] == key[3]) {
            return look_places[at] - 1U;
        }
    }
    if (look_count == LOOKS) {
        told.errors++;
        return 0;
    }
    struct kept_look *made = &looks[look_count];

    memcpy(made->key, key, sizeof key);
    made->look = look_cut(m, under, fog, depth, as, cut);
    made->look.palettes = palette_table;
    made->solid_first = made->solid_last = -1;
    made->solid_count = 0;
    made->adds = m->dst == SA_BLEND_ONE && (m->src == SA_BLEND_ONE || m->src == SA_BLEND_SRC_ALPHA);
    look_places[at] = (uint16_t)++look_count;
    return look_count - 1;
}

/* the PowerVR sorts a see-through model's triangles by each pixel's depth, and the blend list by each triangle's: where
 * a pupil's triangles meet the eye's white, the white's could be drawn last and cover the pupil. a textured material
 * blended by its alpha, at full alpha, has solid pixels (the pupil's middle) and soft ones (its rim): the solid are drawn
 * first, with the opaque, tested and kept in the depth as theirs, and the whole later in the blend list as before. for a
 * solid pixel this is what each pixel's sort draws */
static int solid_first(const sa_cap_material *m, uint32_t fog)
{
    return (m->flags & (SA_MAT_BLEND | SA_MAT_TEXTURE)) == (SA_MAT_BLEND | SA_MAT_TEXTURE) && m->src == 4 && m->dst == 5 &&
           m->alpha == 255 && (fog & 3U) != 3;
}

/* a set's alpha where it hides what lies behind it (cut_hides), and so needs no place in the blend list */
static int hides(const sa_cap_material *m, const struct look *look, uint32_t alpha)
{
    return (look->textured || !(m->flags & SA_MAT_TEXTURE)) && cut_hides(m, alpha, look->format);
}

/* set what differs, and draw count of indices. uniforms and palettes are the models' */
static void put(const struct look *look, const void *stream, const void *uniforms_at, const void *palettes,
                const uint16_t *indices, uint32_t count)
{
    SceGxmContext *c = vita2d_get_context();
    const struct look *last = now.look;

    if (!look->program || !count) {
        return;
    }
    if (last != look) {
        if (!last || last->under != look->under) {
            sceGxmSetVertexProgram(c, vertex_program[look->under]);
            now.uniforms = now.palettes = NULL;
            if (look->under == LOOSE && loose_uniforms) {
                sceGxmSetVertexDefaultUniformBuffer(c, loose_uniforms);
            }
        }
        if (!last || last->program != look->program) {
            sceGxmSetFragmentProgram(c, look->program);
        }
        if (look->uniforms && (!last || last->program != look->program || last->uniforms != look->uniforms)) {
            sceGxmSetFragmentDefaultUniformBuffer(c, look->uniforms);
        }
        if (look->textured && (!now.texture || memcmp(now.texture, &look->texture, sizeof look->texture) != 0)) {
            sceGxmSetFragmentTexture(c, 0, &look->texture);
            now.texture = &look->texture;
        }
        if (!last || last->cull != look->cull) {
            sceGxmSetCullMode(c, look->cull ? SCE_GXM_CULL_CW : SCE_GXM_CULL_NONE);
        }
        if (!last || last->lying != look->lying) {
            /* nearer by what its own slope makes of one pixel. the GPU rounds corners to a part of a pixel, and on a wall seen
             * aslant that is worth more depth than a sign's 0.01 before the wall. only the side it shows is moved: seen from
             * behind, it lies past the surface it is on, and would come through that. the side the game shows runs against
             * the clock, and GXM calls that one the back */
            sceGxmSetBackDepthBias(c, look->lying != 0, 0);
            sceGxmSetFrontDepthBias(c, look->lying == 2, 0); /* but for one that looks down at a floor */
            sceGxmSetTwoSidedEnable(c, look->lying ? SCE_GXM_TWO_SIDED_ENABLED : SCE_GXM_TWO_SIDED_DISABLED);
        }
        if (!last || last->depth != look->depth) {
            sceGxmSetFrontDepthFunc(c, (SceGxmDepthFunc)look->depth);
            sceGxmSetBackDepthFunc(c, (SceGxmDepthFunc)look->depth);
        }
        if (!last || last->write != look->write) {
            const SceGxmDepthWriteMode write = look->write ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED;

            sceGxmSetFrontDepthWriteEnable(c, write);
            sceGxmSetBackDepthWriteEnable(c, write);
        }
        now.look = look;
    }
    if (uniforms_at && now.uniforms != uniforms_at) {
        sceGxmSetVertexDefaultUniformBuffer(c, uniforms_at);
        now.uniforms = uniforms_at;
    }
    if (palettes && now.palettes != palettes) {
        sceGxmSetVertexUniformBuffer(c, 1, palettes);
        now.palettes = palettes;
    }
    if (now.stream != stream) {
        sceGxmSetVertexStream(c, 0, stream);
        now.stream = stream;
    }
    if (sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, count) < 0) {
        told.errors++;
    }
    told.sets++;
}

/* the vertex shader's uniforms, as it finds them. a draw with those of the last shares them. null without room */
static const void *uniforms_put(const float u[UNIFORMS][4])
{
    static float last[UNIFORMS][4];
    uint32_t bytes = sceGxmProgramGetDefaultUniformBufferSize(vertex_gxp[MODELS]);
    float made[UNIFORM_FLOATS] = {0};

    if (uniforms_last && memcmp(last, u, sizeof last) == 0) {
        return uniforms_last;
    }
    for (int i = 0; i < UNIFORMS; i++) {
        memcpy(&made[uniform_at[i]], u[i], 16);
    }
    uniforms_last = frame_room(bytes);
    if (uniforms_last) {
        memcpy(uniforms_last, made, bytes);
        memcpy(last, u, sizeof last);
    }
    return uniforms_last;
}

_Static_assert(CUT_FINER_AT == 12 && CUT_LIT == 0x8000, "vertex_source divides by 4096 and 32768");

/* room for count points, or null */
static struct loose_vertex *points_room(uint32_t count)
{
    if (points_count + count > POINTS) {
        told.errors++;
        return NULL;
    }
    return &points_placed[points_count];
}

/* the next count points are drawn as m: at once, or as the blend list's triangles, whose depths are zs */
static void run_add(uint32_t count, const sa_cap_material *m, uint32_t fog, uint32_t depth, uint32_t as, const float *zs,
                    int screen)
{
    uint32_t look;

    if (!count) {
        return;
    }
    look = look_at(m, LOOSE, fog, depth, as, 0);
    if (!(m->flags & SA_MAT_BLEND)) {
        if (run_count && runs[run_count - 1].look == look && runs[run_count - 1].first + runs[run_count - 1].count == points_count) {
            runs[run_count - 1].count += count;
        } else if (run_count < RUNS) {
            runs[run_count++] = (struct run){points_count, count, look};
        } else {
            told.errors++;
        }
    } else {
        for (uint32_t i = 0; i < count; i += 3) {
            const struct loose_vertex *p = &points_placed[points_count + i];
            const float at[3][3] = {{p[0].at[0], p[0].at[1], p[0].at[2]}, {p[1].at[0], p[1].at[1], p[1].at[2]},
                                    {p[2].at[0], p[2].at[1], p[2].at[2]}};

            item_put(zs[i / 3], look, screen ? SCREEN : 0, points_count + i, at);
        }
    }
    points_count += count;
}

static int touch(const int16_t a[4], const int16_t b[4])
{
    return a[0] <= b[2] && b[0] <= a[2] && a[1] <= b[3] && b[1] <= a[3];
}

/* the sorted triangles in batches. it returns their count */
static uint32_t batches_make(const struct order_place *sorted)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < item_count; i++) {
        int32_t at = (int32_t)(sorted[i].item & ~SCREEN);
        struct item *item = &items[at];
        struct batch *b = NULL;

        item->next = -1;
        for (uint32_t back = 1; back <= count && back <= BACK; back++) {
            struct batch *one = &batches[count - back];

            if (one->look == item->look) {
                b = one;
                break;
            }
            if (touch(one->box, item->box)) {
                break;
            }
        }
        if (!b) {
            if (count == BATCHES) {
                told.errors++;
                break;
            }
            b = &batches[count++];
            *b = (struct batch){.look = item->look, .count = 1, .first = at, .last = at};
            memcpy(b->box, item->box, sizeof b->box);
            continue;
        }
        items[b->last].next = at;
        b->last = at;
        b->count++;
        for (int j = 0; j < 2; j++) {
            b->box[j] = item->box[j] < b->box[j] ? item->box[j] : b->box[j];
            b->box[j + 2] = item->box[j + 2] > b->box[j + 2] ? item->box[j + 2] : b->box[j + 2];
        }
    }
    return count;
}

static int32_t least(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t most(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

/* an item's corners as the GPU sees them, or 0 where they are gone */
static int corners_of(uint32_t item, float corner[3][3])
{
    const struct item *t = &items[item];
    const struct laid *p = t->laid < LAID ? &laid[t->laid] : NULL;

    if (t->laid == LAID_NONE) {
        return 0;
    }
    for (int c = 0; c < 3; c++) {
        const uint32_t v = t->index[c] - (p ? p->first : 0);

        if (!p) {
            memcpy(corner[c], points_placed[v].at, sizeof corner[c]);
        } else if (v >= p->vertices) {
            return 0;
        } else if (!p->from) {
            memcpy(corner[c], laid_points[p->point + v], sizeof corner[c]);
        } else {
            const float *at = p->from[v].at;

            for (int j = 0; j < 3; j++) {
                corner[c][j] = p->rows[j][0] * at[0] + p->rows[j][1] * at[1] + p->rows[j][2] * at[2] + p->rows[j][3];
            }
        }
    }
    return 1;
}

/* a see-through floor under a shadow goes before it. by the middle of its triangle, one that reaches far toward the eye
 * goes after, and hides the shadow in some pictures and not in others: Amy's last scene, on the Egg Carrier's glass */
static void shades_apply(void)
{
    int16_t all[4] = {INT16_MAX, INT16_MAX, INT16_MIN, INT16_MIN};
    float farthest = 0;

    if (!shade_count) {
        return;
    }
    for (uint32_t k = 0; k < shade_count; k++) {
        for (int j = 0; j < 2; j++) {
            all[j] = (int16_t)least(all[j], shades[k].box[j]);
            all[j + 2] = (int16_t)most(all[j + 2], shades[k].box[j + 2]);
        }
        farthest = fmaxf(farthest, shades[k].z);
    }
    for (uint32_t t = 0; t < item_count; t++) {
        float at[3][3];
        int placed = 0;

        if (places[t].z > farthest || !touch(items[t].box, all) || items[t].laid >= LAID_NONE || laid[items[t].laid].shadow) {
            continue;
        }
        for (uint32_t k = 0; k < shade_count; k++) {
            if (places[t].z > shades[k].z || !touch(items[t].box, shades[k].box)) {
                continue;
            }
            if (!placed && !(placed = corners_of(t, at))) {
                break;
            }
            if (cut_under((const float(*)[3])at, (const float(*)[3])shades[k].at, shades[k].corners)) {
                places[t].z = shades[k].z * 1.0001F;
                told.under++;
            }
        }
    }
    told.shades += shade_count;
}

/* the items as they are drawn: farther first, those as far in the order given, the screen's last (order.c), and each
 * after what lies behind it where both show (behind.c) */
static const struct order_place *places_sort(void)
{
    struct order_place *sorted = order_places(places, places_other, item_count, SCREEN) == places ? places : places_other;
    const unsigned long long from = sceKernelGetSystemTimeWide();
    uint8_t wanted;

    behind_count(items->box, sizeof *items, item_count, item_sizes);
    wanted = behind_wanted();
    for (uint32_t i = 0; i < item_count; i++) {
        const uint32_t at = sorted[i].item & ~SCREEN;

        const struct item *t = &items[at];

        if (item_sizes[at] >= wanted && t->low >= 0.5F && t->laid != LAID_NONE) {
            behind_add(i, t->box, t->solid ? BEHIND_SOLID : looks[t->look].adds ? BEHIND_ADDS : BEHIND_ANY, t->low, t->high);
        }
    }
    behind_apply(sorted, sorted == places ? places_other : places, corners_of);
    told.looked += behind_told.looked;
    told.tests += behind_told.tests;
    told.moved += behind_told.moved;
    told.behind += sceKernelGetSystemTimeWide() - from;
    return sorted;
}

/* the solid pixels of see-through models, a draw for each look. it returns the indices' end */
static uint16_t *solids_put(const void *base, uint16_t *index)
{
    for (uint32_t i = 0; i < look_count && solid_count; i++) {
        const struct kept_look *l = &looks[i];
        uint16_t *to = index;

        for (int32_t at = l->solid_first; at >= 0; at = solids[at].next) {
            memcpy(to, &solid_index[solids[at].first], solids[at].count * sizeof *to);
            to += solids[at].count;
        }
        put(&l->look, base, NULL, l->look.palettes, index, l->solid_count);
        index = to;
    }
    return index;
}

static void the_rest(void)
{
    const void *base = frame_memory[frame % FRAMES];
    uint32_t opaque = 0, count;
    struct loose_vertex *points;
    uint16_t *index;

    for (uint32_t i = 0; i < run_count; i++) {
        opaque += runs[i].count;
    }
    points = points_count ? frame_room(points_count * sizeof *points) : NULL;
    index = opaque + item_count + solid_used ? frame_room((opaque + item_count * 3 + solid_used) * 2) : NULL;
    if (!index || (points_count && !points)) {
        return;
    }
    if (points) {
        memcpy(points, points_placed, points_count * sizeof *points);
    }
    for (uint32_t i = 0; i < run_count; i++) {
        for (uint32_t k = 0; k < runs[i].count; k++) {
            index[k] = (uint16_t)(runs[i].first + k);
        }
        put(&looks[runs[i].look].look, points, NULL, NULL, index, runs[i].count);
        index += runs[i].count;
    }
    index = solids_put(base, index);
    shades_apply();
    count = batches_make(places_sort());
    for (uint32_t i = 0; i < count; i++) {
        const struct batch *b = &batches[i];
        const struct look *look = &looks[b->look].look;
        uint16_t *to = index;

        for (int32_t at = b->first; at >= 0; at = items[at].next, to += 3) {
            memcpy(to, items[at].index, 6);
        }
        put(look, look->under == LOOSE ? points : base, NULL, look->under == LOOSE ? NULL : look->palettes, index, b->count * 3);
        index = to;
    }
    told.runs += run_count;
    told.sorted += item_count;
    told.pieces += count;
}

/* the background, behind everything. the GPU's depth starts at its nearest here, and this sets it to the farthest */
static void background(uint32_t color)
{
    static const uint16_t order[6] = {0, 1, 2, 2, 1, 3};
    const float away = 1e6F;
    struct scene_vertex *corner = frame_room(4 * sizeof *corner);
    uint16_t *indices = frame_room(sizeof order);
    static const sa_cap_material plain;
    float u[UNIFORMS][4];

    if (!corner || !indices) {
        return;
    }
    memset(corner, 0, 4 * sizeof *corner);
    for (int i = 0; i < 4; i++) {
        corner[i].at[0] = i & 1 ? 1.0F : -1.0F;
        corner[i].at[1] = i & 2 ? 1.0F : -1.0F;
    }
    memcpy(indices, order, sizeof order);
    palettes_ready();
    memset(u, 0, sizeof u);
    u[RX][0] = u[RY][1] = u[RZ][3] = away;
    color_of(u[PAL_ADD], color | 0xff000000U);
    const struct look *look = &looks[look_at(&plain, MODELS, 2, 7, 0, 0)].look;
    const void *made = uniforms_put(u);

    if (made) {
        put(look, corner, made, palette_table, indices, 6);
    }
}

static void place(const float u[UNIFORMS][4], const struct scene_vertex *v, float out[3])
{
    for (int i = 0; i < 3; i++) {
        const float *row = u[RX + i];

        out[i] = row[0] * v->at[0] + row[1] * v->at[1] + row[2] * v->at[2] + row[3];
    }
}

/* ---- a see-through meshset. each of its vertices is placed once, and each of its triangles goes into the list ---- */
struct placed_box {
    int16_t low[2], high[2]; /* where a vertex lies on the screen, two pixels to each side */
};
/* the bits of a vertex's depth, and of the depth at which a triangle from it is cut (cut_wanted). those above 0 compare
 * as their floats do, and a core moves integers to its branches sooner */
struct placed_depth {
    int32_t z, deep;
};
static struct placed_box *boxes;
static struct placed_depth *depths;
static uint32_t placed_room;
static const int32_t one_bits = 0x3f800000; /* 1.0 */

/* four at a time: each step of one vertex waits for its last, some nine cycles, and three others fill the wait. so it
 * reads up to three past the last, which copy_of leaves room for */
static void place_all(const float u[UNIFORMS][4], const struct scene_vertex *v, uint32_t count)
{
    const float32x4_t rx = vld1q_f32(u[RX]), ry = vld1q_f32(u[RY]), rz = vld1q_f32(u[RZ]);
    const float32x4_t one = vdupq_n_f32(1.0F), two = vdupq_n_f32(2.0F), far = vdupq_n_f32(1000.0F), back = vdupq_n_f32(-1000.0F);

    if (count + 3 > placed_room) {
        free(boxes);
        free(depths);
        placed_room = count + 1024;
        boxes = malloc(placed_room * sizeof *boxes);
        depths = malloc(placed_room * sizeof *depths);
        if (!boxes || !depths) {
            abort();
        }
    }
    for (uint32_t i = 0; i < count; i += 4) {
        const float32x4x2_t a = vtrnq_f32(vld1q_f32(v[i].at), vld1q_f32(v[i + 1].at)),
                            b = vtrnq_f32(vld1q_f32(v[i + 2].at), vld1q_f32(v[i + 3].at));
        const float32x4_t x = vcombine_f32(vget_low_f32(a.val[0]), vget_low_f32(b.val[0])),
                          y = vcombine_f32(vget_low_f32(a.val[1]), vget_low_f32(b.val[1])),
                          z = vcombine_f32(vget_high_f32(a.val[0]), vget_high_f32(b.val[0]));
        float32x4_t px = vmulq_lane_f32(x, vget_low_f32(rx), 0), py = vmulq_lane_f32(x, vget_low_f32(ry), 0),
                    w = vmulq_lane_f32(x, vget_low_f32(rz), 0);

        __builtin_prefetch(&v[i + 8]);
        __builtin_prefetch(&v[i + 9]);
        __builtin_prefetch(&v[i + 10]);
        __builtin_prefetch(&v[i + 11]);
        px = vmlaq_lane_f32(px, y, vget_low_f32(rx), 1);
        py = vmlaq_lane_f32(py, y, vget_low_f32(ry), 1);
        w = vmlaq_lane_f32(w, y, vget_low_f32(rz), 1);
        px = vmlaq_lane_f32(px, z, vget_high_f32(rx), 0);
        py = vmlaq_lane_f32(py, z, vget_high_f32(ry), 0);
        w = vmlaq_lane_f32(w, z, vget_high_f32(rz), 0);
        px = vaddq_f32(px, vdupq_lane_f32(vget_high_f32(rx), 1));
        py = vaddq_f32(py, vdupq_lane_f32(vget_high_f32(ry), 1));
        w = vaddq_f32(w, vdupq_lane_f32(vget_high_f32(rz), 1));

        const float32x4_t near = vmaxq_f32(w, one);
        const uint32x4_t before = vcltq_f32(w, one); /* one through the GPU's near plane may reach anywhere */
        float32x4_t over = vrecpeq_f32(near);

        over = vmulq_f32(over, vrecpsq_f32(near, over));
        over = vmulq_f32(over, vrecpsq_f32(near, over));
        px = vmulq_n_f32(vmulq_f32(px, over), 363.0F);
        py = vmulq_n_f32(vmulq_f32(py, over), 272.0F);

        int16x4x4_t box;
        float32x4x2_t depth;

        box.val[0] = vqmovn_s32(vcvtq_s32_f32(vsubq_f32(vbslq_f32(before, back, vmaxq_f32(px, back)), two)));
        box.val[1] = vqmovn_s32(vcvtq_s32_f32(vsubq_f32(vbslq_f32(before, back, vmaxq_f32(py, back)), two)));
        box.val[2] = vqmovn_s32(vcvtq_s32_f32(vaddq_f32(vbslq_f32(before, far, vminq_f32(px, far)), two)));
        box.val[3] = vqmovn_s32(vcvtq_s32_f32(vaddq_f32(vbslq_f32(before, far, vminq_f32(py, far)), two)));
        depth.val[0] = w;
        depth.val[1] = vmaxq_f32(vaddq_f32(near, vdupq_n_f32(12.0F)), vmulq_n_f32(near, 1.1875F));
        vst4_s16(boxes[i].low, box);
        vst2q_f32((float *)&depths[i], depth);
    }
}

static float float_of(int32_t bits)
{
    float f;

    memcpy(&f, &bits, sizeof f);
    return f;
}

/* count vertices into the picture's memory, each naming its uniforms. it returns the first's place there, for an index */
static uint32_t vertices_put(const struct scene_vertex *v, uint32_t count, uint32_t own)
{
    struct scene_vertex *to = frame_room(count * sizeof *to);

    if (!to) {
        return UINT32_MAX;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint16x8_t end = vsetq_lane_u16((uint16_t)own, vld1q_u16((const uint16_t *)&v[i] + 8), 7);

        vst1q_f32((float *)&to[i], vld1q_f32((const float *)&v[i]));
        vst1q_u16((uint16_t *)&to[i] + 8, end);
    }
    return (uint32_t)((const uint8_t *)to - frame_memory[frame % FRAMES]) / (uint32_t)sizeof *to;
}

static float32x4_t color_at(uint32_t place)
{
    const uint8x8_t argb = vreinterpret_u8_u32(vld1_dup_u32(&palette_words[place]));
    const uint16x4_t rgba = vget_low_u16(vmovl_u8(vtbl1_u8(argb, vcreate_u8(0x0300010203000102ULL))));

    return vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(rgba)), 1.0F / 255.0F);
}

/* the colors vertex_source gives a corner: its light, and its offset color */
static void corner_lit(const float u[UNIFORMS][4], const struct scene_vertex *v, float32x4_t *light, float32x4_t *offset)
{
    const float d = v->normal[0] * u[LIGHT][0] + v->normal[1] * u[LIGHT][1] + v->normal[2] * u[LIGHT][2];
    const float i = fminf(fmaxf(u[AMB][0] + fmaxf(u[AMB][1] * d, u[AMB][2]), 0.0F), 1.0F);
    const uint32_t entry = (uint32_t)fminf(fmaxf(d * 127.5F + 127.5F, 0.0F), 255.0F) * 2;
    const uint32_t own = u[ROWS_OF][2] != 0.0F ? SA_PALETTES * SA_PALETTE_ENTRIES * 2 + v->point
                                               : (uint32_t)u[ROWS_OF][1] + entry + 1;

    *light = vmlaq_n_f32(vmlaq_f32(vld1q_f32(u[PAL_ADD]), color_at((uint32_t)u[ROWS_OF][0] + entry), vld1q_f32(u[PAL_MUL])),
                         vld1q_f32(u[LIT]), i);
    *offset = vmulq_f32(color_at(own), vld1q_f32(u[OFS_MUL]));
}

/* a triangle too deep to sort whole, or one through the plane of a sheet, else null: its pieces. their corners lie at the GPU's
 * near plane or past it */
static void deep_put(const float u[UNIFORMS][4], const struct scene_vertex its[3], const float *plane, uint32_t look,
                     uint32_t own, int shadow, uint8_t solid)
{
    struct scene_vertex corner[3] = {its[0], its[1], its[2]};
    float32x4_t light[3], offset[3];
    const int lit = u[LIGHT][3] == 0.0F; /* else it mirrors, and needs its normals for that */
    static struct cut_point points[CUT_POINTS];
    static struct cut_piece pieces[CUT_PIECES];
    static struct placed_box at_box[CUT_POINTS];
    const float32x4_t to_even = vdupq_n_f32(12582912.0F); /* 1.5 * 2^23: a small float added to it ends in its nearest integer */
    const float32x4_t none = vdupq_n_f32(0.0F), full = vdupq_n_f32(1.0F);
    const uint32_t finer = cut_finer(corner);
    float at[3][3];
    uint32_t count, used, first;
    struct scene_vertex *to;
    uint32_t kept = LAID_NONE;

    for (int i = 0; i < 3; i++) {
        place(u, &corner[i], at[i]);
    }
    /* each corner's normal becomes its share of the three corners' colors: all of its own */
    for (int i = 0; i < 3 && lit; i++) {
        for (int j = 0; j < 3; j++) {
            corner[i].normal[j] = i == j ? 1.0F : 0.0F;
        }
    }
    count = cut_triangle(corner, (const float(*)[3])at, plane, points, &used, pieces);
    told.cut++;
    told.through += plane != NULL;
    if (!count) {
        return;
    }
    for (int i = 0; i < 3 && lit; i++) {
        corner_lit(u, &its[i], &light[i], &offset[i]);
    }
    to = frame_room(used * sizeof *to);
    if (!to) {
        return;
    }
    first = (uint32_t)((const uint8_t *)to - frame_memory[frame % FRAMES]) / (uint32_t)sizeof *to;
    if (laid_count < LAID && laid_point_count + used <= LAID_POINTS) {
        kept = laid_count++;
        laid[kept] = (struct laid){.first = first, .vertices = used, .point = laid_point_count, .shadow = shadow};
        for (uint32_t i = 0; i < used; i++) {
            laid_points[laid_point_count][0] = points[i].x;
            laid_points[laid_point_count][1] = points[i].y;
            laid_points[laid_point_count++][2] = points[i].z;
        }
    }
    for (uint32_t i = 0; i < used; i++) {
        const struct cut_point *p = &points[i];
        const float32x4_t row0 = vld1q_f32(p->at), row2 = vld1q_f32(p->uv);
        float32x4_t row1 = vld1q_f32(p->normal);
        uint16x4_t names = vdup_n_u16((uint16_t)(p->point | finer << CUT_FINER_AT));
        const int16x4_t uv = vreinterpret_s16_s32(vget_low_s32(vreinterpretq_s32_f32(vmlaq_n_f32(to_even, row2, (float)(1U << finer)))));

        if (lit) {
            const float32x2_t of = vget_low_f32(row1), last = vget_high_f32(row1);
            float32x4_t color = vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(light[0], of, 0), light[1], of, 1), light[2], last, 0);
            float32x4_t more = vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(offset[0], of, 0), offset[1], of, 1), offset[2], last, 0);

            /* the light in 4095ths, and half the offset after the point */
            color = vaddq_f32(vmulq_n_f32(vminq_f32(vmaxq_f32(color, none), full), 4095.0F), vdupq_n_f32(0.5F));
            more = vminq_f32(vmaxq_f32(more, none), full);
            color = vmlaq_n_f32(vcvtq_f32_u32(vcvtq_u32_f32(color)), more, 0.5F);
            row1 = vcombine_f32(vget_low_f32(color), vset_lane_f32(vget_lane_f32(vget_high_f32(color), 0), last, 0));
            names = vdup_lane_u16(vreinterpret_u16_u32(vcvt_u32_f32(vmla_n_f32(vdup_n_f32(0.5F), vget_high_f32(more), 4095.0F))), 2);
            names = vorr_u16(names, vdup_n_u16((uint16_t)(CUT_LIT | finer << CUT_FINER_AT)));
        }
        names = vset_lane_u16((uint16_t)own, names, 1);
        const float32x2_t z = vget_high_f32(row2), xy = vext_f32(vget_high_f32(row0), vget_high_f32(row0), 1);
        const float32x2_t both = vset_lane_f32(vgetq_lane_f32(row1, 3), xy, 1);
        const float32x2_t deep = vdup_lane_f32(z, 0);
        float32x2_t over = vrecpe_f32(deep), seen;
        int32x2_t low, high;

        /* at, then the normal from its x on, as scene_vertex has them */
        vst1q_f32((float *)to + i * 8, vsetq_lane_f32(vgetq_lane_f32(row1, 0), row0, 3));
        vst1q_f32((float *)to + i * 8 + 4,
                  vcombine_f32(vext_f32(vget_low_f32(row1), vget_high_f32(row1), 1),
                               vset_lane_f32(vget_lane_f32(vreinterpret_f32_u16(names), 0),
                                             vreinterpret_f32_s16(vuzp_s16(uv, uv).val[0]), 1)));
        over = vmul_f32(over, vrecps_f32(deep, over));
        over = vmul_f32(over, vrecps_f32(deep, over));
        seen = vmul_f32(vmul_f32(both, over), (float32x2_t){363.0F, 272.0F});
        seen = vmax_f32(vmin_f32(seen, vdup_n_f32(1000.0F)), vdup_n_f32(-1000.0F));
        low = vcvt_s32_f32(vsub_f32(seen, vdup_n_f32(2.0F)));
        high = vcvt_s32_f32(vadd_f32(seen, vdup_n_f32(2.0F)));
        vst1_s16(at_box[i].low, vuzp_s16(vreinterpret_s16_s32(low), vreinterpret_s16_s32(high)).val[0]);
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint16_t *k = pieces[i].at;
        const struct placed_box *a = &at_box[k[0]], *b = &at_box[k[1]], *c = &at_box[k[2]];
        struct item *item = &items[item_count];

        if (item_count == ITEMS) {
            told.errors++;
            return;
        }
        for (int j = 0; j < 2; j++) {
            item->box[j] = (int16_t)least(a->low[j], least(b->low[j], c->low[j]));
            item->box[j + 2] = (int16_t)most(a->high[j], most(b->high[j], c->high[j]));
        }
        if (item->box[0] > 362 || item->box[2] < -362 || item->box[1] > 271 || item->box[3] < -271) {
            continue; /* off the screen */
        }
        for (int j = 0; j < 3; j++) {
            item->index[j] = (uint16_t)(first + k[j]);
        }
        item->look = (uint16_t)look;
        item->low = fminf(points[k[0]].z, fminf(points[k[1]].z, points[k[2]].z));
        item->high = fmaxf(points[k[0]].z, fmaxf(points[k[1]].z, points[k[2]].z));
        item->laid = (uint16_t)kept;
        item->solid = solid;
        places[item_count] = (struct order_place){.z = pieces[i].z, .item = item_count};
        item_count++;
    }
}

/* the shadow whose places in the list are those from item_from on */
static void shade_put(const float u[UNIFORMS][4], const struct scene_vertex *vertices, uint32_t count, uint32_t item_from)
{
    struct shade *s = &shades[shade_count];

    if (item_count == item_from || count > SHADE_CORNERS || shade_count == SHADES) {
        return;
    }
    s->corners = count;
    s->z = 0;
    s->box[0] = s->box[1] = INT16_MAX;
    s->box[2] = s->box[3] = INT16_MIN;
    for (uint32_t i = 0; i < count; i++) {
        place(u, &vertices[i], s->at[i]);
    }
    for (uint32_t i = item_from; i < item_count; i++) {
        s->z = fmaxf(s->z, places[i].z);
        for (int j = 0; j < 2; j++) {
            s->box[j] = (int16_t)least(s->box[j], items[i].box[j]);
            s->box[j + 2] = (int16_t)most(s->box[j + 2], items[i].box[j + 2]);
        }
    }
    shade_count++;
}

/* solid: the look its solid pixels are drawn in first, or -1. shadow: it is one. plane: a sheet's that it goes through, or null */
static void blend_put(const float u[UNIFORMS][4], struct scene_mesh *mesh, const struct scene_set *set, uint32_t look,
                      int32_t solid, int shadow, const float *plane)
{
    const struct mesh_copy *copy = copy_of(mesh);
    const uint16_t *k = copy->indices + set->first, *over = k + set->count;
    const uint32_t solid_from = solid_used, item_from = item_count;
    uint32_t first = UINT32_MAX, own, kept = LAID_NONE;
    float *rows = frame_room(UNIFORMS * 4 * sizeof *rows);

    if (!rows || solid_used + set->count > SOLID_INDICES || solid_count == SOLIDS) {
        told.errors++;
        return;
    }
    memcpy(rows, u, UNIFORMS * 4 * sizeof *rows);
    own = (uint32_t)((const uint8_t *)rows - frame_memory[frame % FRAMES]) / 64;
    place_all(u, copy->vertices + set->vertex, set->vertices);
    for (; k < over; k += 3) {
        const uint32_t at[3] = {k[0] - set->vertex, k[1] - set->vertex, k[2] - set->vertex};
        const struct placed_box *a = &boxes[at[0]], *b = &boxes[at[1]], *c = &boxes[at[2]];
        const struct placed_depth *az = &depths[at[0]], *bz = &depths[at[1]], *cz = &depths[at[2]];
        const int32_t high = most(az->z, most(bz->z, cz->z));
        const int32_t left = least(a->low[0], least(b->low[0], c->low[0])), top = least(a->low[1], least(b->low[1], c->low[1])),
                      right = most(a->high[0], most(b->high[0], c->high[0])),
                      bottom = most(a->high[1], most(b->high[1], c->high[1]));

        if (high <= one_bits || left > 362 || right < -362 || top > 271 || bottom < -271) {
            continue; /* behind the eye, or off the screen */
        }
        if (first == UINT32_MAX) {
            first = vertices_put(copy->vertices + set->vertex, set->vertices, own);
            if (first == UINT32_MAX) {
                return;
            }
            if (laid_count < LAID) {
                kept = laid_count++;
                laid[kept] = (struct laid){.first = first, .vertices = set->vertices, .from = copy->vertices + set->vertex,
                                           .shadow = shadow};
                memcpy(laid[kept].rows, u[RX], sizeof laid[kept].rows);
            }
        }
        if (solid >= 0) {
            for (int j = 0; j < 3; j++) {
                solid_index[solid_used++] = (uint16_t)(first + at[j]);
            }
        }
        /* all that behind.c looks at, by the box without its margins. Tails' tail whole, through both the water and the foam,
         * had each of the three wait for another, and the foam went over the water */
        const int through = plane && (right - left - 4) * (bottom - top - 4) >= BEHIND_LEAST &&
                            cut_through(plane, copy->vertices[k[0]].at, copy->vertices[k[1]].at, copy->vertices[k[2]].at);

        if (through || high > least(az->deep, least(bz->deep, cz->deep))) {
            const struct scene_vertex corner[3] = {copy->vertices[k[0]], copy->vertices[k[1]], copy->vertices[k[2]]};

            deep_put(u, corner, through ? plane : NULL, look, own, shadow, solid >= 0);
            continue;
        }
        if (item_count == ITEMS) {
            told.errors++;
            return;
        }
        struct item *item = &items[item_count];

        item->look = (uint16_t)look;
        item->index[0] = (uint16_t)(first + at[0]);
        item->index[1] = (uint16_t)(first + at[1]);
        item->index[2] = (uint16_t)(first + at[2]);
        item->box[0] = (int16_t)left;
        item->box[1] = (int16_t)top;
        item->box[2] = (int16_t)right;
        item->box[3] = (int16_t)bottom;
        item->low = float_of(least(az->z, least(bz->z, cz->z)));
        item->high = float_of(high);
        item->laid = (uint16_t)kept;
        item->solid = solid >= 0;
        places[item_count] = (struct order_place){.z = (float_of(az->z) + float_of(bz->z) + float_of(cz->z)) / 3.0F,
                                                  .item = item_count};
        item_count++;
    }
    if (shadow) {
        shade_put(u, copy->vertices + set->vertex, set->vertices, item_from);
    }
    if (solid_used > solid_from) {
        struct kept_look *l = &looks[solid];

        solids[solid_count] = (struct solid){solid_from, solid_used - solid_from, -1};
        if (l->solid_last < 0) {
            l->solid_first = (int32_t)solid_count;
        } else {
            solids[l->solid_last].next = (int32_t)solid_count;
        }
        l->solid_last = (int32_t)solid_count++;
        l->solid_count += solid_used - solid_from;
    }
}

/* a meshset's box lies off the screen, past one of its edges or nearer than the GPU cuts */
static int off_screen(const float u[UNIFORMS][4], const struct scene_set *set)
{
    float p[3], reach[3];

    for (int i = 0; i < 3; i++) {
        const float *row = u[RX + i];

        p[i] = row[0] * set->middle[0] + row[1] * set->middle[1] + row[2] * set->middle[2] + row[3];
    }
    for (int i = 0; i < 3; i++) {
        /* rows x and y each against z, for both edges: |x +- z| reaches at most |x|'s and |z|'s together */
        const float *row = u[RX + i];

        reach[i] = fabsf(row[0]) * set->reach[0] + fabsf(row[1]) * set->reach[1] + fabsf(row[2]) * set->reach[2];
    }
    return p[2] + reach[2] < 1.0F || fabsf(p[0]) - reach[0] > (p[2] + reach[2]) * 1.01F ||
           fabsf(p[1]) - reach[1] > (p[2] + reach[2]) * 1.01F;
}

static float point_zs[POINTS / 3]; /* the depths of the triangles about to be added */

static void on_draw(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list,
                    const struct scene_shade *shade, const sa_view *v)
{
    const float *w = d->object_to_world, *look = v->world_to_view;
    const sa_shade *sh = &shade->shade;
    float u[UNIFORMS][4], light[3];
    float32x4_t view[3];
    const float32x4_t w0 = vld1q_f32(w), w1 = vld1q_f32(w + 4), w2 = vld1q_f32(w + 8);
    int no_write = (sh->flags & SA_SHADE_NO_DEPTH_WRITE) != 0;
    int white = 0, specular = (list->materials[0].flags & SA_MAT_SPECULAR) != 0;
    uint32_t palette = sh->palette & 7;

    /* the game sent nothing for a draw out of its view: one with every point nearer than the near clip, as a model
     * around a first-person camera lies. no picture shows it, as engine/pc/backend.cpp shows none */
    if (!drawing || d->flags & SA_DRAW_OUT) {
        return;
    }
    if (sh->mode == SA_SHADE_LIGHTS) {
        told.lights++;
    }
    told.draws++;
    palettes_ready();
    for (int i = 0; i < 3; i++) {
        view[i] = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(w0, look[i * 4]), w1, look[i * 4 + 1]), w2, look[i * 4 + 2]);
        view[i] = vaddq_f32(view[i], vsetq_lane_f32(look[i * 4 + 3], vdupq_n_f32(0), 3));
        light[i] = w[i] * sh->light[0] + w[4 + i] * sh->light[1] + w[8 + i] * sh->light[2];
    }
    memset(u, 0, sizeof u);
    vst1q_f32(u[RX], vsubq_f32(vmulq_n_f32(vmlaq_n_f32(vmulq_n_f32(view[0], v->focal[0]), view[2], v->center[0]), 1.0F / 320.0F),
                               view[2]));
    vst1q_f32(u[RY], vsubq_f32(view[2], vmulq_n_f32(vmlaq_n_f32(vmulq_n_f32(view[1], v->focal[1]), view[2], v->center[1]),
                                                    1.0F / 240.0F)));
    vst1q_f32(u[RZ], view[2]);
    vst1q_f32(u[NX], vsetq_lane_f32(0, view[0], 3));
    vst1q_f32(u[NY], vsetq_lane_f32(0, view[1], 3));
    memcpy(u[LIGHT], light, sizeof light);
    u[ROWS_OF][0] = (float)(palette * 512);
    u[ROWS_OF][1] = (float)((palette + (uint32_t)specular) * 512);
    u[ROWS_OF][3] = fog_nearer;
    for (uint32_t i = 0; i < mesh->set_count; i++) {
        const sa_cap_material *m = &list->materials[mesh->sets[i].material];
        int blend = (m->flags & SA_MAT_BLEND) != 0, unlit = (m->flags & SA_MAT_UNLIT) != 0;
        float *mul = u[PAL_MUL], *add = u[PAL_ADD], *lit = u[LIT], *amb = u[AMB], *ofs = u[OFS_MUL];

        white = white || (m->flags & SA_MAT_WHITE) != 0;
        if (mesh->sets[i].count == 0) {
            continue;
        }
        if (off_screen(u, &mesh->sets[i])) {
            told.off++;
            continue;
        }
        if (sh->mode == SA_SHADE_LIGHTS) {
            const struct mesh_copy *copy = copy_of(mesh);
            uint32_t count = mesh->sets[i].count;
            struct loose_vertex *to = points_room(count);

            if (to) {
                loose_lit(d, copy->vertices, copy->indices + mesh->sets[i].first, count, m, shade->lights, v, to);
                for (uint32_t k = 0; k + 2 < count; k += 3) {
                    point_zs[k / 3] = (to[k].at[2] + to[k + 1].at[2] + to[k + 2].at[2]) / 3.0F;
                }
                run_add(count, m, sh->fog, sh->depth, sh->flags, point_zs, 0);
            }
            continue;
        }
        for (int j = 0; j < 4; j++) {
            mul[j] = add[j] = lit[j] = amb[j] = ofs[j] = 0.0F;
        }
        u[ROWS_OF][2] = 0.0F;
        u[LIGHT][3] = m->flags & SA_MAT_ENV ? 1.0F : 0.0F;
        if (sh->mode != SA_SHADE_PALETTE) {
            int whole = sh->mode == SA_SHADE_LINEAR && unlit;

            color_of(whole ? add : lit, m->diffuse);
            add[3] = (float)(m->diffuse >> 24) / 255.0F;
            lit[3] = 0.0F;
            amb[0] = mesh->has_normals ? sh->ambient : 1.0F;
            amb[1] = mesh->has_normals ? -sh->diffuse : 0.0F;
            amb[2] = sh->mode == SA_SHADE_RAMP ? 0.0F : -1e9F;
        } else {
            if (m->flags & SA_MAT_CONSTANT) {
                color_of(add, d->tint);
            } else if ((blend && unlit) || white || !mesh->has_normals) {
                add[0] = add[1] = add[2] = 1.0F;
            } else {
                mul[0] = mul[1] = mul[2] = 1.0F;
            }
            add[3] = blend || m->flags & SA_MAT_CONSTANT ? (float)m->alpha / 255.0F : 1.0F;
            if (unlit && m->flags & SA_MAT_TEXTURE) {
                u[ROWS_OF][2] = 1.0F;
                ofs[0] = ofs[1] = ofs[2] = ofs[3] = 1.0F;
            } else if (mesh->has_normals) {
                ofs[0] = ofs[1] = ofs[2] = ofs[3] = 1.0F;
            }
        }
        sa_cap_material solid_one;
        uint32_t depth = sh->depth, what = look_at(m, blend ? MANY : MODELS, sh->fog, depth, sh->flags, 0);

        if (blend && !no_write && (sh->fog & 3U) != 3 && hides(m, &looks[what].look, (uint32_t)(add[3] * 255.0F + 0.5F))) {
            solid_one = *m;
            solid_one.flags &= (uint16_t)~SA_MAT_BLEND;
            m = &solid_one;
            depth = SA_DEPTH_GEQUAL; /* nearer or level, as the blend list tests */
            blend = 0;
            what = look_at(m, MODELS, sh->fog, depth, sh->flags, 0);
            told.hiding++;
        }
        if (blend) {
            const struct scene_set *set = &mesh->sets[i];
            int solid = solid_first(m, sh->fog) && !no_write;
            float plane[4];
            /* what adds to the picture looks much the same on either side */
            int through = !looks[what].adds && cut_sheet_through(sheets_last, sheet_last_count, set->middle, set->reach, w, plane);

            sheet_count = cut_sheet_add(sheets, sheet_count, set->middle, set->reach, w);
            blend_put(u, mesh, set, what, solid ? (int32_t)look_at(m, MANY, sh->fog, sh->depth, sh->flags & SA_SHADE_LYING_BOTH, 1) : -1,
                      (d->flags & SA_DRAW_SHADOW) != 0, through ? plane : NULL);
            continue;
        }
        const void *made = uniforms_put(u);

        if (made) {
            put(&looks[what].look, mesh->vertices, made, palette_table, mesh->indices + mesh->sets[i].first, mesh->sets[i].count);
        }
    }
}

static sa_cap_material material_of(uint32_t texture, int textured, int blend, uint8_t src, uint8_t dst, uint8_t filter)
{
    sa_cap_material m;

    memset(&m, 0, sizeof m);
    m.texture = texture;
    m.flags = (uint16_t)((textured && texture != SA_CAP_NONE ? SA_MAT_TEXTURE : 0) | (blend ? SA_MAT_BLEND : 0));
    m.src = src;
    m.dst = dst;
    m.filter = filter;
    m.mip_bias = 4;
    return m;
}

static void on_sprite(const sa_sprite *s, const sa_view *v)
{
    struct loose_vertex *to = drawing ? points_room(6) : NULL;
    sa_cap_material m = material_of((uint32_t)s->texture, 1, s->flags & SA_SPRITE_ALPHA, s->src, s->dst, s->filter);
    float z;

    if (to) {
        uint32_t count = loose_sprite(s, v, to, &z);
        const float zs[2] = {z, z};

        run_add(count, &m, s->fog, s->depth, 0, zs, (s->flags & SA_SPRITE_SCREEN) != 0);
        told.sprites++;
    }
}

static void on_triangles(const sa_triangles *t, const sa_point *p, uint32_t n, const sa_view *v)
{
    uint32_t count = loose_room(t);
    struct loose_vertex *to = drawing && sa_triangles_points(t->form, t->count) <= n ? points_room(count) : NULL;
    sa_cap_material m = material_of((uint32_t)t->texture, t->flags & SA_TRIANGLES_TEXTURE, t->flags & SA_TRIANGLES_BLEND, t->src,
                                    t->dst, t->filter);
    int screen = (t->flags & SA_TRIANGLES_SCREEN) != 0;

    if (!to) {
        return;
    }
    count = loose_triangles(t, p, v, to, point_zs);
    told.strips++;
    run_add(count, &m, t->fog, t->depth, 0, point_zs, screen);
}

static const struct hud_view *hud_now; /* the picture's in hand */
static void on_end(const sa_cap_end *e)
{
    unsigned long long before;

    (void)e;
    if (!drawing) {
        return;
    }
    before = sceKernelGetSystemTimeWide();
    told.drawing_ms += before - began;
    the_rest();
    /* what follows, the filter and the panel, sets the front's state alone */
    sceGxmSetTwoSidedEnable(vita2d_get_context(), SCE_GXM_TWO_SIDED_DISABLED);
    told.resting += sceKernelGetSystemTimeWide() - before;
    before = sceKernelGetSystemTimeWide();
    if (filtered) {
        vita2d_end_drawing();
        vita2d_start_drawing();
        filter_present((SCREEN_W - picture_width) / 2.0F, picture_width, NULL);
    }
    if (hud_now) {
        hud_view_draw(hud_now, picture_width, frame_room);
    }
    vita2d_end_drawing();
    vita2d_swap_buffers();
    told.swapping += sceKernelGetSystemTimeWide() - before;
    if (gxm_gpu_time) {
        before = sceKernelGetSystemTimeWide();
        sceGxmFinish(vita2d_get_context());
        told.finishing += sceKernelGetSystemTimeWide() - before;
    }
    drawing = 0;
    told.pictures++;
    frame++;
    leave_now(frame % FRAMES);
}

static const struct scene_sink sink = {
    .room = mesh_room, .gone = mesh_gone, .picture = on_picture, .palettes = on_palettes, .draw = on_draw,
    .sprite = on_sprite, .triangles = on_triangles, .texture = on_texture, .texels = on_texels,
    .texture_gone = on_texture_gone, .end = on_end};

/* ---- the hand-over: two pictures' records, one drawn and one waiting ---- */
static struct {
    uint8_t *records;
    size_t bytes, room;
    struct hud_view hud;
} hand[2];
static int given, taken; /* semaphores: full hands, empty hands */
static uint32_t give_at;

void gxm_picture(const uint8_t *records, size_t bytes)
{
    uint32_t host = native_fpu_host();
    unsigned long long before = sceKernelGetSystemTimeWide();

    sceKernelWaitSema(taken, 1, NULL);
    gxm_waited += sceKernelGetSystemTimeWide() - before;
    if (hand[give_at].room < bytes) {
        free(hand[give_at].records);
        hand[give_at].room = bytes + bytes / 2;
        hand[give_at].records = malloc(hand[give_at].room);
    }
    if (!hand[give_at].records) {
        abort();
    }
    memcpy(hand[give_at].records, records, bytes);
    hand[give_at].bytes = bytes;
    native_fpu_game(host);
    hud_view_take(&hand[give_at].hud);
    host = native_fpu_host();
    give_at ^= 1;
    sceKernelSignalSema(given, 1);
    native_fpu_game(host);
}

int gxm_wait(void)
{
    SceUInt second = 1000000;

    if (taken > 0) {
        if (sceKernelWaitSema(taken, 2, &second) < 0) {
            return 0;
        }
        sceKernelSignalSema(taken, 2);
    }
    return 1;
}

/* ---- the settings panel over the frozen picture (panel.h) ----
 * while the panel holds the game no records come, and the draw thread rests. the game's thread draws here: the last
 * picture, a dark box and the panel's lines. the picture is the filter's offscreen one (filter.h) where the game's last
 * picture went there: unfiltered, and kept while the game is frozen, so no copy. else it is copied once from the
 * screen, as the game's own, unfiltered. either is drawn through the panel's working filter (its Graphics tab), live,
 * or plain where that is Off. a filter picked over the copy moves the copy into the offscreen picture, which the
 * filter's first pick makes, and gives the copy back: video memory is short with a filter on */
#define BOX_W 608
#define BOX_H 220
#define SIDE_W 384 /* the Graphics tab's box: the screen's left 40 % */
static vita2d_texture *held_picture; /* the copy, only while the panel shows */
static vita2d_texture *hold_source; /* held_picture, or filter_picture() */
static vita2d_pgf *panel_font;
static int holding, hold_failed, hold_began, hold_busy_told, hold_plain;
static float hold_x, hold_width; /* the picture's rectangle, as the game's last picture had it */
static uint32_t hold_shows, side_shows;
static unsigned long long hold_copy, hold_drawing, side_drawing;

static unsigned video_free_kb(void)
{
    SceKernelFreeMemorySizeInfo left = {.size = sizeof left};

    return sceKernelGetFreeMemorySize(&left) >= 0 ? (unsigned)(left.size_cdram / 1024) : 0;
}

/* 1 when the panel can draw, 0 when it never can this open, -1 when the draw thread is busy: try again */
static int hold_begin(void)
{
    SceDisplayFrameBuf shown = {.size = sizeof shown};
    const uint8_t *from;
    uint8_t *to;
    unsigned long long before = sceKernelGetSystemTimeWide();
    uint32_t pitch, stride;

    if (!gxm_wait()) {
        if (!hold_busy_told) {
            fprintf(stderr, "panel: draw thread busy\n");
            hold_busy_told = 1;
        }
        return -1;
    }
    vita2d_wait_rendering_done();
    if (!panel_font) {
        sceSysmoduleLoadModule(SCE_SYSMODULE_PGF);
        panel_font = vita2d_load_default_pgf();
    }
    if (!panel_font) {
        fprintf(stderr, "panel: no font to draw with\n");
        return 0;
    }
    hold_width = picture_width > 0 ? picture_width : (float)SCREEN_W;
    hold_x = (SCREEN_W - hold_width) / 2.0F;
    native_picture_width = (int)hold_width;
    hold_shows = side_shows = 0;
    hold_drawing = side_drawing = 0;
    hold_plain = 0;
    if (filtered && filter_picture()) {
        hold_source = filter_picture();
        hold_copy = 0;
        fprintf(stderr, "panel: the picture from the filter's offscreen one, no copy; %u KB of video free\n",
                video_free_kb());
        return 1;
    }
    held_picture = vita2d_create_empty_texture(SCREEN_W, SCREEN_H);
    if (!held_picture) {
        fprintf(stderr, "panel: no texture to draw with; %u KB of video free\n", video_free_kb());
        return 0;
    }
    from = vita2d_get_current_fb();
    pitch = sceDisplayGetFrameBuf(&shown, SCE_DISPLAY_SETBUF_NEXTFRAME) >= 0 && shown.pitch ? shown.pitch : 1024;
    stride = vita2d_texture_get_stride(held_picture);
    to = vita2d_texture_get_datap(held_picture);
    for (int y = 0; y < SCREEN_H; y++) {
        memcpy(to + y * stride, from + y * pitch * 4, SCREEN_W * 4);
    }
    hold_source = held_picture;
    hold_copy = sceKernelGetSystemTimeWide() - before;
    fprintf(stderr, "panel: the picture copied (%u KB); %u KB of video free\n",
            (unsigned)(SCREEN_H * stride / 1024), video_free_kb());
    return 1;
}

/* a filter picked over the copy: the offscreen picture made (filter_init, as at a filter's first picture), the copy
 * moved into it and given back. 0 where that fails: the picture then stays plain for this open */
static int hold_offscreen(void)
{
    unsigned long long before;
    vita2d_texture *picture;
    const uint8_t *from;
    uint8_t *to;
    uint32_t from_stride, to_stride;

    if (hold_source != held_picture) {
        return 1;
    }
    if (hold_plain) {
        return 0;
    }
    before = sceKernelGetSystemTimeWide();
    if (!filter_init() || !(picture = filter_picture())) {
        hold_plain = 1;
        fprintf(stderr, "panel: no offscreen picture, the preview stays plain; %u KB of video free\n", video_free_kb());
        return 0;
    }
    vita2d_wait_rendering_done(); /* nothing reads the copy now */
    from = vita2d_texture_get_datap(held_picture);
    from_stride = vita2d_texture_get_stride(held_picture);
    to = vita2d_texture_get_datap(picture);
    to_stride = vita2d_texture_get_stride(picture);
    for (int y = 0; y < SCREEN_H; y++) {
        memcpy(to + y * to_stride, from + y * from_stride, SCREEN_W * 4);
    }
    vita2d_free_texture(held_picture);
    held_picture = NULL;
    hold_source = picture;
    fprintf(stderr, "panel: the copy moved into the offscreen picture and given back, %.2f ms; %u KB of video free\n",
            (double)(sceKernelGetSystemTimeWide() - before) / 1000, video_free_kb());
    return 1;
}

/* a triangle pointing left (-1) or right (1), its tip at x */
static void arrow(float x, float y, int way, unsigned color)
{
    vita2d_color_vertex *v = vita2d_pool_memalign(3 * sizeof *v, sizeof(vita2d_color_vertex));

    if (!v) {
        return;
    }
    v[0] = (vita2d_color_vertex){x, y, 0.5F, color};
    v[1] = (vita2d_color_vertex){x - way * 12.0F, y - 9.0F, 0.5F, color};
    v[2] = (vita2d_color_vertex){x - way * 12.0F, y + 9.0F, 0.5F, color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 3);
}

#define PANEL_WORD 110 /* a word this wide has room anywhere: "Sprung" needn't be as short as "Jump" */
/* a text of another language is drawn no wider than its English one, which the panel is laid out for, or than PANEL_WORD */
static float panel_scale(vita2d_pgf *font, float size, const char *text)
{
    const char *english = tr_english(text);

    if (english) {
        const int room = vita2d_pgf_text_width(font, size, english), wide = vita2d_pgf_text_width(font, size, text);
        const int most = room > PANEL_WORD ? room : PANEL_WORD;

        if (wide > most) {
            size *= (float)most / (float)wide;
        }
    }
    return size;
}

static int panel_width(vita2d_pgf *font, float size, const char *text)
{
    return vita2d_pgf_text_width(font, panel_scale(font, size, text), text);
}

static void panel_text(vita2d_pgf *font, int x, int y, unsigned color, float size, const char *text)
{
    vita2d_pgf_draw_text(font, x, y, color, panel_scale(font, size, text), text);
}

/* the tabs, as "Display | Graphics", the shown one white, from x along the line at y, smaller where they are wider than
 * room. right: x is where they end */
static void tab_bar(const struct panel_view *view, int x, int y, int room, int right)
{
    static const char sep[] = " | ";
    float size = 1.1F;
    int wide = 0;

    for (int t = 0; t < view->tabs; t++) {
        wide += panel_width(panel_font, size, view->tab_name[t]);
        wide += t ? panel_width(panel_font, size, sep) : 0;
    }
    if (wide > room) {
        size *= (float)room / (float)wide;
        wide = room;
    }
    if (right) {
        x -= wide;
    }
    for (int t = 0; t < view->tabs; t++) {
        if (t) {
            panel_text(panel_font, x, y, 0xff808080U, size, sep);
            x += panel_width(panel_font, size, sep);
        }
        panel_text(panel_font, x, y, t == view->tab ? 0xffffffffU : 0xff808080U, size, view->tab_name[t]);
        x += panel_width(panel_font, size, view->tab_name[t]);
    }
}

/* a row's value between its arrows, the left arrow's tip at x */
static void row_value(const char *value, int x, int y, int at, unsigned color)
{
    const int w = panel_width(panel_font, 1.1F, value);

    panel_text(panel_font, x + 24, y, color, 1.1F, value);
    if (at) {
        arrow((float)x, y - 8.0F, -1, color);
        arrow((float)(x + 48 + w), y - 8.0F, 1, color);
    }
}

/* the Display and Debug tabs, and the panel without tabs: the box in the middle, taller past two rows */
static void display_box(const struct panel_view *view)
{
    const int notes = view->page == PAGE_DOWNLOADS ? 60 : 0;
    const int height = BOX_H + (view->rows > 2 ? (view->rows - 2) * 36 : 0) + notes;
    const float left = (SCREEN_W - BOX_W) / 2.0F, top = (SCREEN_H - height) / 2.0F;

    vita2d_draw_rectangle(left, top, BOX_W, height, 0xe6000000U); /* black, 90% */
    panel_text(panel_font, (int)left + 28, (int)top + 44, 0xffffffffU, 1.4F, view->title);
    if (view->tabs > 1) {
        tab_bar(view, (int)(left + BOX_W) - 28, (int)top + 44, BOX_W - 200, 1);
    }
    for (int i = 0; i < view->rows && i < PANEL_ROWS; i++) {
        const int y = (int)top + 100 + i * 36;
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U; /* yellow on the cursor's row */

        panel_text(panel_font, (int)left + 40, y, color, 1.1F, view->label[i]);
        if (view->value[i]) {
            row_value(view->value[i], (int)left + 300, y, at && !view->fixed[i], color);
        }
    }
    for (int i = 0; notes && i < 2; i++) {
        if (view->note[i]) {
            /* a file's name can be long */
            const int wide = panel_width(panel_font, 0.95F, view->note[i]);
            const float size = wide > BOX_W - 68 ? 0.95F * (float)(BOX_W - 68) / (float)wide : 0.95F;

            panel_text(panel_font, (int)left + 40, (int)(top + height) - 82 + i * 26,
                       i && view->warns ? 0xff6080ffU : 0xffc0c0c0U, size, view->note[i]);
        }
    }
    if (view->hint) {
        panel_text(panel_font, (int)left + 28, (int)(top + height) - 20, 0xffa0a0a0U, 0.9F, view->hint);
    }
}

/* the Graphics tab: a box down the screen's left, lighter, so most of the picture shows through its filter. a row's
 * bar, ten parts, lies under its line; the hint breaks at its gaps where it is too wide */
#define SIDE_ROW 50
static void graphics_box(const struct panel_view *view)
{
    const int left = 28, right = SIDE_W - 16;
    char line[128];
    const char *hint = view->hint;
    int lines = 0, y;
    const char *starts[8];
    int lengths[8];

    vita2d_draw_rectangle(0, 0, SIDE_W, SCREEN_H, 0xb3000000U); /* black, 70% */
    panel_text(panel_font, left, 44, 0xffffffffU, 1.4F, view->title);
    tab_bar(view, left, 84, SIDE_W - 2 * left, 0);
    for (int i = 0; i < view->rows && i < PANEL_ROWS; i++) {
        const int row_y = 136 + i * SIDE_ROW;
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U;

        panel_text(panel_font, left, row_y, color, 1.1F, view->label[i]);
        if (view->value[i]) {
            const int w = panel_width(panel_font, 1.1F, view->value[i]);
            int x = right - 48 - w;

            if (x > 200) {
                x = 200;
            }
            row_value(view->value[i], x, row_y, at, color);
        }
        if (view->bar[i] >= 0) {
            const float part = (right - left - 9 * 4) / 10.0F;
            const int filled = view->bar[i] / 10;

            for (int k = 0; k < 10; k++) {
                vita2d_draw_rectangle(left + k * (part + 4), row_y + 8.0F, part, 8,
                                      k < filled ? color : 0xff484848U);
            }
        }
    }
    /* the hint's pieces, split at its three-space gaps, joined while they fit */
    while (hint && *hint && lines < 8) {
        const char *gap = strstr(hint, "   ");
        int n = gap ? (int)(gap - hint) : (int)strlen(hint);

        if (lines > 0 && lengths[lines - 1] + 3 + n < (int)sizeof line) {
            snprintf(line, sizeof line, "%.*s", lengths[lines - 1] + 3 + n, starts[lines - 1]);
            if (panel_width(panel_font, 0.9F, line) <= right - left) {
                lengths[lines - 1] += 3 + n;
                hint += n;
                hint += gap ? 3 : 0;
                continue;
            }
        }
        starts[lines] = hint;
        lengths[lines++] = n;
        hint += n;
        hint += gap ? 3 : 0;
    }
    y = SCREEN_H - 20 - (lines - 1) * 24;
    for (int i = 0; i < lines; i++, y += 24) {
        snprintf(line, sizeof line, "%.*s", lengths[i], starts[i]);
        panel_text(panel_font, left, y, 0xffa0a0a0U, 0.9F, line);
    }
}

/* ---- the Controls tab: a row for each Dreamcast button, a column for each of the Vita's inputs ---- */
#define GRID_W 880
#define GRID_H 496
#define GRID_ROW 46
#define CELL 56
#define ICON 13.0F
#define DIM 0xff585858U

/* a ring between two radii, or a disc where the inner is 0 */
static void ring(float x, float y, float outer, float inner, unsigned color)
{
    enum { SIDES = 24 };
    vita2d_color_vertex *v = vita2d_pool_memalign(2 * (SIDES + 1) * sizeof *v, sizeof(vita2d_color_vertex));

    if (!v) {
        return;
    }
    for (int i = 0; i <= SIDES; i++) {
        const float a = i * (2.0F * 3.14159265F / SIDES), c = cosf(a), s = sinf(a);

        v[2 * i] = (vita2d_color_vertex){x + c * outer, y + s * outer, 0.5F, color};
        v[2 * i + 1] = (vita2d_color_vertex){x + c * inner, y + s * inner, 0.5F, color};
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 2 * (SIDES + 1));
}

/* a line 3 wide */
static void stroke(float x0, float y0, float x1, float y1, unsigned color)
{
    vita2d_color_vertex *v = vita2d_pool_memalign(4 * sizeof *v, sizeof(vita2d_color_vertex));
    const float dx = x1 - x0, dy = y1 - y0, k = 1.5F / sqrtf(dx * dx + dy * dy);
    const float ax = dx * k, ay = dy * k; /* the ends go on half a width, so corners close */

    if (!v) {
        return;
    }
    v[0] = (vita2d_color_vertex){x0 - ax - ay, y0 - ay + ax, 0.5F, color};
    v[1] = (vita2d_color_vertex){x0 - ax + ay, y0 - ay - ax, 0.5F, color};
    v[2] = (vita2d_color_vertex){x1 + ax - ay, y1 + ay + ax, 0.5F, color};
    v[3] = (vita2d_color_vertex){x1 + ax + ay, y1 + ay - ax, 0.5F, color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}

static void letter(float x, float y, const char *text, unsigned color)
{
    const float size = 1.0F;

    panel_text(panel_font, (int)(x - panel_width(panel_font, size, text) / 2.0F), (int)y + 7,
                         color, size, text);
}

/* a frame of lines about a middle */
static void outline(float x, float y, float w, float h, unsigned color)
{
    stroke(x - w, y - h, x + w, y - h, color);
    stroke(x + w, y - h, x + w, y + h, color);
    stroke(x + w, y + h, x - w, y + h, color);
    stroke(x - w, y + h, x - w, y - h, color);
}

/* one of the Vita's inputs, in its own color where it is lit */
static void input_icon(int input, float x, float y, int lit)
{
    static const unsigned colors[INPUTS] = {0xffffa070U, 0xff6060ffU, 0xffd080ffU, 0xffa0e060U, 0xffffffffU,
                                            0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU};
    static const signed char ways[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    const unsigned color = lit ? colors[input] : DIM;
    const float r = ICON;

    switch (input) {
    case INPUT_CROSS:
        stroke(x - r * 0.75F, y - r * 0.75F, x + r * 0.75F, y + r * 0.75F, color);
        stroke(x - r * 0.75F, y + r * 0.75F, x + r * 0.75F, y - r * 0.75F, color);
        break;
    case INPUT_CIRCLE:
        ring(x, y, r, r - 3.0F, color);
        break;
    case INPUT_SQUARE:
        outline(x, y, r * 0.8F, r * 0.8F, color);
        break;
    case INPUT_TRIANGLE:
        stroke(x, y - r * 0.9F, x + r, y + r * 0.7F, color);
        stroke(x + r, y + r * 0.7F, x - r, y + r * 0.7F, color);
        stroke(x - r, y + r * 0.7F, x, y - r * 0.9F, color);
        break;
    case INPUT_L:
    case INPUT_R:
        outline(x, y, r * 1.2F, r * 0.85F, color);
        letter(x, y, input == INPUT_L ? "L" : "R", color);
        break;
    default: { /* the right stick: its cap, and an arrow to the side it is pushed to */
        const float dx = ways[input - INPUT_STICK_LEFT][0], dy = ways[input - INPUT_STICK_LEFT][1];
        const float tx = x + dx * 21.0F, ty = y + dy * 17.0F; /* a cell is wider than tall */

        ring(x - dx * 4.0F, y - dy * 4.0F, 10.0F, 7.0F, color);
        ring(x - dx * 4.0F, y - dy * 4.0F, 3.5F, 0.0F, color);
        stroke(tx, ty, tx - dx * 6.0F - dy * 6.0F, ty - dy * 6.0F - dx * 6.0F, color);
        stroke(tx, ty, tx - dx * 6.0F + dy * 6.0F, ty - dy * 6.0F + dx * 6.0F, color);
    }
    }
}

/* a Dreamcast button: a letter on its color, the triggers grey boxes */
static void control_icon(int button, float x, float y)
{
    static const unsigned colors[CONTROLS] = {0xff3030d8U, 0xffd87830U, 0xff20b8e8U, 0xff40a840U, 0xffa0a0a0U,
                                              0xffa0a0a0U};

    if (button == CONTROL_L || button == CONTROL_R) {
        vita2d_draw_rectangle(x - 17.0F, y - 13.0F, 34.0F, 26.0F, colors[button]);
    } else {
        ring(x, y, 16.0F, 0.0F, colors[button]);
    }
    letter(x, y, control_button_key(button), button == CONTROL_X || button >= CONTROL_L ? 0xff000000U : 0xffffffffU);
}

static void controls_box(const struct panel_view *view)
{
    const float left = (SCREEN_W - GRID_W) / 2.0F, top = (SCREEN_H - GRID_H) / 2.0F;

    vita2d_draw_rectangle(left, top, GRID_W, GRID_H, 0xe6000000U);
    panel_text(panel_font, (int)left + 28, (int)top + 44, 0xffffffffU, 1.4F, view->title);
    tab_bar(view, (int)(left + GRID_W) - 28, (int)top + 44, GRID_W - 200, 1);
    for (int i = 0; i < view->rows; i++) {
        const float y = top + 92.0F + (float)(i * GRID_ROW);
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U;

        if (i >= CONTROLS) {
            panel_text(panel_font, (int)left + 40, (int)y + 8, color, 1.1F, view->label[i]);
            if (view->value[i]) {
                panel_text(panel_font, (int)left + 272, (int)y + 8, color, 1.1F, view->value[i]);
            }
            continue;
        }
        control_icon(i, left + 54.0F, y);
        panel_text(panel_font, (int)left + 86, (int)y + 8, color, 1.1F, view->label[i]);
        for (int input = 0; input < INPUTS; input++) {
            const float x = left + 296.0F + (float)(input * CELL);
            const int lit = view->controls->to[input] == i && !controls_idle(view->controls, input);

            if (lit) {
                vita2d_draw_rectangle(x - 25.0F, y - 20.0F, 50.0F, 40.0F, 0xff504038U);
            }
            if (at && input == view->column) {
                outline(x, y, 25.0F, 20.0F, 0xff40d0ffU);
            }
            input_icon(input, x, y, lit);
        }
    }
    panel_text(panel_font, (int)left + 28, (int)(top + GRID_H) - 20, 0xffa0a0a0U, 0.9F, view->hint);
}

/* the Saves tab: a line for each backup, its name, date and time, and a question over them */
#define LIST_W 800
#define LIST_H 472
#define LIST_ROW 36
#define ASK_W 600
#define ASK_LINE 30
static void draw_clipped(const char *words, int x, int y, unsigned color, int room)
{
    char line[NATIVE_BACKUP_FILE + 4];
    size_t length;

    snprintf(line, sizeof line - 4, "%s", words);
    length = strlen(line);
    while (length && panel_width(panel_font, 1.1F, line) > room) {
        /* a letter less, and the bytes that go with it */
        do {
            length--;
        } while (length && (line[length] & 0xc0) == 0x80);
        strcpy(line + length, "...");
    }
    panel_text(panel_font, x, y, color, 1.1F, line);
}

/* a triangle pointing up (-1) or down (1), its tip at y */
static void list_arrow(float x, float y, int way, unsigned color)
{
    vita2d_color_vertex *v = vita2d_pool_memalign(3 * sizeof *v, sizeof(vita2d_color_vertex));

    if (!v) {
        return;
    }
    v[0] = (vita2d_color_vertex){x, y, 0.5F, color};
    v[1] = (vita2d_color_vertex){x - 9.0F, y - way * 12.0F, 0.5F, color};
    v[2] = (vita2d_color_vertex){x + 9.0F, y - way * 12.0F, 0.5F, color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 3);
}

static void saves_box(const struct panel_view *view)
{
    const struct saves_view *saves = view->saves;
    const int left = (SCREEN_W - LIST_W) / 2, top = (SCREEN_H - LIST_H) / 2;

    vita2d_draw_rectangle(left, top, LIST_W, LIST_H, 0xe6000000U);
    panel_text(panel_font, left + 28, top + 44, 0xffffffffU, 1.4F, view->title);
    tab_bar(view, left + LIST_W - 28, top + 44, LIST_W - 200, 1);
    for (int i = 0; i < saves->rows; i++) {
        const struct saves_row *row = &saves->row[i];
        const int y = top + 96 + i * LIST_ROW;
        const unsigned color = i == saves->cursor ? 0xff40d0ffU : row->damaged ? 0xff7070c0U : 0xffc0c0c0U;

        draw_clipped(row->name, left + 40, y, color, 440);
        panel_text(panel_font, left + 500, y, color, 1.1F, row->damaged ? tr("damaged") : row->date);
        panel_text(panel_font, left + 680, y, color, 1.1F, row->damaged ? "" : row->time);
    }
    if (saves->above) {
        list_arrow((float)(left + LIST_W - 22), (float)(top + 80), -1, 0xffa0a0a0U);
    }
    if (saves->below) {
        list_arrow((float)(left + LIST_W - 22), (float)(top + 96 + (SAVES_ROWS - 1) * LIST_ROW), 1, 0xffa0a0a0U);
    }
    vita2d_draw_rectangle(left + 28, top + 374, LIST_W - 56, 1, 0xff606060U);
    panel_text(panel_font, left + 28, top + 404, 0xffe0e0e0U, 1.0F, saves->detail);
    panel_text(panel_font, left + 28, top + LIST_H - 20, 0xffa0a0a0U, 0.9F, saves->hint);
    if (saves->ask) {
        const char *line = saves->ask;
        int lines = 1, x, y;

        for (const char *c = line; *c; c++) {
            lines += *c == '\n';
        }
        x = (SCREEN_W - ASK_W) / 2;
        y = (SCREEN_H - (lines * ASK_LINE + 84)) / 2;
        vita2d_draw_rectangle(x - 2, y - 2, ASK_W + 4, lines * ASK_LINE + 88, 0xff40d0ffU);
        vita2d_draw_rectangle(x, y, ASK_W, lines * ASK_LINE + 84, 0xff181818U);
        for (int i = 0; i < lines; i++) {
            char words[NATIVE_BACKUP_FILE];
            const size_t length = strcspn(line, "\n");

            snprintf(words, sizeof words, "%.*s", (int)length, line);
            draw_clipped(words, x + 28, y + 42 + i * ASK_LINE, 0xffffffffU, ASK_W - 56);
            line += length + (line[length] == '\n');
        }
        panel_text(panel_font, x + 28, y + lines * ASK_LINE + 62, 0xff40d0ffU, 1.1F, saves->ask_hint);
    }
}

static struct hud_view hold_hud;
static void *hold_room(uint32_t bytes)
{
    return vita2d_pool_memalign(bytes, 16);
}

/* the VMU's screen being placed: its four corners in the loading screen's blue, and what to do, at the bottom */
#define CORNER_LONG 22
#define CORNER_THICK 4
#define CORNER_BLUE 0xffe08a1aU
static void placing_marks(const struct panel_view *view)
{
    const struct vmu_place at = vmu_place_of(view->hud, (int)hold_width);
    const int w = VMU_W * at.zoom, h = VMU_H * at.zoom, wide = panel_width(panel_font, 1.1F, view->hint);

    for (int i = 0; i < 4; i++) {
        const int right = i & 1, low = i >> 1;
        const float x = (float)(at.x + (right ? w : -CORNER_THICK)), y = (float)(at.y + (low ? h : -CORNER_THICK));

        vita2d_draw_rectangle(right ? x + CORNER_THICK - CORNER_LONG : x, y, CORNER_LONG, CORNER_THICK, CORNER_BLUE);
        vita2d_draw_rectangle(x, low ? y + CORNER_THICK - CORNER_LONG : y, CORNER_THICK, CORNER_LONG, CORNER_BLUE);
    }
    vita2d_draw_rectangle(0, SCREEN_H - 44, SCREEN_W, 44, 0xb3000000U);
    panel_text(panel_font, (SCREEN_W - wide) / 2, SCREEN_H - 15, 0xffffffffU, 1.1F, view->hint);
}

int gxm_hold_show(const struct panel_view *view)
{
    const struct filter_choice *choice = view->graphics;
    const int graphics = view->page == PAGE_GRAPHICS;
    unsigned long long before;
    SceGxmContext *c;
    int through = 0;

    if (!holding) {
        holding = 1;
        hold_began = hold_failed = hold_busy_told = 0;
    }
    if (!hold_began && !hold_failed) {
        int began = hold_begin();

        hold_began = began > 0;
        hold_failed = began == 0;
    }
    if (hold_failed) {
        return 0; /* the panel closes: nothing to see */
    }
    if (!hold_began) {
        return 1; /* the draw thread was busy: no drawing this vsync */
    }
    before = sceKernelGetSystemTimeWide();
    if (choice && choice->filter > FILTER_OFF && choice->filter < FILTERS) {
        through = hold_offscreen(); /* before the drawing starts: it may wait for the GPU */
    }
    vita2d_set_clear_color(0xff000000U);
    vita2d_start_drawing();
    c = vita2d_get_context();
    sceGxmSetViewport(c, SCREEN_W / 2.0F, SCREEN_W / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(c, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
    sceGxmSetCullMode(c, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(c, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(c, SCE_GXM_DEPTH_WRITE_DISABLED);
    /* through the working filter (which sets the same state), or plain */
    if (!through || !filter_present(hold_x, hold_width, choice)) {
        vita2d_draw_texture(hold_source, 0, 0);
    }
    if (view->hud) {
        hud_view_held(&hold_hud, view->hud, view->placing);
        hud_view_draw(&hold_hud, hold_width, hold_room);
    }
    if (view->placing) {
        placing_marks(view);
    } else if (graphics || view->page == PAGE_VMU) {
        graphics_box(view);
    } else if (view->page == PAGE_CONTROLS) {
        controls_box(view);
    } else if (view->page == PAGE_SAVES) {
        saves_box(view);
    } else {
        display_box(view);
    }
    vita2d_end_drawing();
    keyboard_draw();
    vita2d_swap_buffers();
    before = sceKernelGetSystemTimeWide() - before;
    hold_drawing += before;
    hold_shows++;
    if (graphics) {
        side_drawing += before;
        side_shows++;
    }
    return 1;
}

void gxm_hold_end(void)
{
    if (!holding) {
        return;
    }
    holding = 0;
    if (hold_began || held_picture) {
        vita2d_wait_rendering_done();
    }
    if (!hold_failed && hold_shows) {
        fprintf(stderr, "panel: drawn %u vsyncs, %.2f ms each on the game's thread; the picture's copy %.2f ms\n",
                (unsigned)hold_shows, (double)hold_drawing / 1000 / hold_shows, (double)hold_copy / 1000);
        if (side_shows) {
            fprintf(stderr, "panel: the Graphics tab %u vsyncs, %.2f ms each\n", (unsigned)side_shows,
                    (double)side_drawing / 1000 / side_shows);
        }
    }
    if (held_picture) { /* the copy lives only while the panel shows: its 2 MB of video memory back */
        vita2d_free_texture(held_picture);
        held_picture = NULL;
    }
    hold_source = NULL;
}

/* each WINDOW pictures, what core 1 spent on them: a part of the game, as the title, apart from the rest */
#define WINDOW 120
static void window_tell(void)
{
    static uint32_t pictures, sets, draws, sorted, sprites, strips, made;
    static unsigned long long reading, making, drawing_ms, resting, swapping, finishing;

    if (told.pictures - pictures < WINDOW) {
        return;
    }
    fprintf(stderr, "picture: %u-%u: models %.2f ms, the see-through sorted and put %.2f, the swap %.2f\n", pictures,
            told.pictures, (double)(told.drawing_ms - drawing_ms) / 1000 / WINDOW,
            (double)(told.resting - resting) / 1000 / WINDOW, (double)(told.swapping - swapping) / 1000 / WINDOW);
    fprintf(stderr, "picture: %u-%u: %.2f ms a picture on core 1, %.2f of it making %u textures; %u sets, %u draws, "
            "%u sorted, %u sprites, %u strips a picture\n", pictures, told.pictures,
            (double)(told.reading - reading) / 1000 / WINDOW, (double)(told.making - making) / 1000 / WINDOW,
            told.made - made, (told.sets - sets) / WINDOW, (told.draws - draws) / WINDOW,
            (told.sorted - sorted) / WINDOW, (told.sprites - sprites) / WINDOW, (told.strips - strips) / WINDOW);
    if (gxm_gpu_time) {
        fprintf(stderr, "gpu: %u-%u: %.2f ms a picture (finish wait)\n", pictures, told.pictures,
                (double)(told.finishing - finishing) / 1000 / WINDOW);
    }
    pictures = told.pictures, sets = told.sets, draws = told.draws, sorted = told.sorted;
    sprites = told.sprites, strips = told.strips, made = told.made;
    reading = told.reading, making = told.making;
    drawing_ms = told.drawing_ms, resting = told.resting, swapping = told.swapping;
    finishing = told.finishing;
}

static int draw_thread(SceSize size, void *unused)
{
    uint32_t at = 0;

    (void)size, (void)unused;
    __asm__ volatile("vmsr fpscr, %0" : : "r"(1U << 24)); /* to nearest, tiny numbers as zero */
    for (;;) {
        unsigned long long before;

        sceKernelWaitSema(given, 1, NULL);
        before = sceKernelGetSystemTimeWide();
        hud_now = &hand[at].hud;
        scene_take(&sink, hand[at].records, hand[at].bytes);
        before = sceKernelGetSystemTimeWide() - before;
        gxm_took = (unsigned)before;
        told.reading += before;
        window_tell();
        at ^= 1;
        sceKernelSignalSema(taken, 1);
    }
    return 0;
}

struct part {
    const char *name;
    uint16_t at;
    uint8_t format, count;
};
static const struct part model_parts[4] = {{"at", offsetof(struct scene_vertex, at), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                           {"normal", offsetof(struct scene_vertex, normal), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                           {"uv", offsetof(struct scene_vertex, uv), SCE_GXM_ATTRIBUTE_FORMAT_S16, 2},
                                           {"point", offsetof(struct scene_vertex, point), SCE_GXM_ATTRIBUTE_FORMAT_U16, 1}};
/* the point's place with own, which follows it */
static const struct part many_parts[4] = {{"at", offsetof(struct scene_vertex, at), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                          {"normal", offsetof(struct scene_vertex, normal), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                          {"uv", offsetof(struct scene_vertex, uv), SCE_GXM_ATTRIBUTE_FORMAT_S16, 2},
                                          {"point", offsetof(struct scene_vertex, point), SCE_GXM_ATTRIBUTE_FORMAT_U16, 2}};
static const struct part loose_parts[4] = {{"at", offsetof(struct loose_vertex, at), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                           {"uv", offsetof(struct loose_vertex, uv), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2},
                                           {"base", offsetof(struct loose_vertex, base), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4},
                                           {"offset", offsetof(struct loose_vertex, offset), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4}};

static const char *many_source(void)
{
    static char source[sizeof vertex_source + 32];

    snprintf(source, sizeof source, "#define MANY 1\n%s", vertex_source);
    return source;
}

static int vertex_make(int which, const char *source, const struct part *parts, uint32_t count, uint16_t stride)
{
    const SceGxmVertexStream stream = {stride, SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    SceGxmVertexAttribute attributes[4];
    SceGxmShaderPatcherId id;
    int result;

    vertex_gxp[which] = program_of(KEYS + (uint32_t)which, source, SHARK_VERTEX_SHADER);
    if (!vertex_gxp[which] || sceGxmShaderPatcherRegisterProgram(vita2d_get_shader_patcher(), vertex_gxp[which], &id) < 0) {
        return 0;
    }
    for (uint32_t i = 0; i < count; i++) {
        const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(vertex_gxp[which], parts[i].name);

        if (!p) {
            fprintf(stderr, "gxm: vertex shader %d lost %s\n", which, parts[i].name);
            return 0;
        }
        attributes[i] = (SceGxmVertexAttribute){0, parts[i].at, parts[i].format, parts[i].count,
                                                (uint16_t)sceGxmProgramParameterGetResourceIndex(p)};
    }
    result = sceGxmShaderPatcherCreateVertexProgram(vita2d_get_shader_patcher(), id, attributes, count, &stream, 1,
                                                    &vertex_program[which]);
    if (result < 0) {
        fprintf(stderr, "gxm: no vertex program %d: %#x\n", which, (unsigned)result);
        return 0;
    }
    return 1;
}

int gxm_open(void)
{
    void *pool;
    int result, thread;

    if ((result = vita2d_init()) < 0) {
        fprintf(stderr, "gxm: vita2d: %#x\n", (unsigned)result);
        return 0;
    }
    vita2d_set_vblank_wait(0);
    pool = gpu_memory("meshes", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, MESH_POOL);
    if (!pool || !(mesh_pool = sceClibMspaceCreate(pool, MESH_POOL)) || !textures_open()) {
        fprintf(stderr, "gxm: no memory for meshes or textures\n");
        return 0;
    }
    for (int i = 0; i < FRAMES; i++) {
        if (!(frame_memory[i] = gpu_memory("frame", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FRAME_BYTES))) {
            return 0;
        }
    }
    for (int i = 0; i < TABLES; i++) {
        /* a picture's own memory does where there is no room */
        tables[i].at = sceClibMspaceMemalign(mesh_pool, 64, PALETTE_WORDS * 4 * sizeof(float));
    }
    shark_install_log_cb(shark_says);
    shark_set_warnings_level(SHARK_WARN_SILENT);
    if ((result = shark_init(NULL)) < 0) {
        fprintf(stderr, "gxm: no shader compiler (ur0:data/libshacccg.suprx): %#x\n", (unsigned)result);
        return 0;
    }
    kept_read();
    if (!vertex_make(MODELS, vertex_source, model_parts, 4, sizeof(struct scene_vertex)) ||
        !vertex_make(MANY, many_source(), many_parts, 4, sizeof(struct scene_vertex)) ||
        !vertex_make(LOOSE, loose_source, loose_parts, 4, sizeof(struct loose_vertex)) ||
        !(loose_nearer = sceGxmProgramFindParameterByName(vertex_gxp[LOOSE], "nearer"))) {
        return 0;
    }
    for (int i = 0; i < UNIFORMS; i++) {
        static const float marks[4] = {1, 2, 3, 4};
        const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(vertex_gxp[MODELS], uniform_names[i]);
        float probe[UNIFORM_FLOATS] = {0};
        uint32_t at = 0;

        if (p && sceGxmProgramGetDefaultUniformBufferSize(vertex_gxp[MODELS]) <= sizeof probe) {
            sceGxmSetUniformDataF(probe, p, 0, 4, marks);
        }
        while (at + 4 <= UNIFORM_FLOATS && memcmp(&probe[at], marks, sizeof marks) != 0) {
            at++;
        }
        if (at + 4 > UNIFORM_FLOATS) {
            fprintf(stderr, "gxm: the vertex shader's %s isn't where four floats fit\n", uniform_names[i]);
            return 0;
        }
        uniform_at[i] = at;
    }
    given = sceKernelCreateSema("pictures given", 0, 0, 2, NULL);
    taken = sceKernelCreateSema("pictures taken", 0, 2, 2, NULL);
    thread = sceKernelCreateThread("draw", draw_thread, 0x10000100, 0x40000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (given < 0 || taken < 0 || thread < 0 || sceKernelStartThread(thread, 0, NULL) < 0) {
        fprintf(stderr, "gxm: no thread to draw on\n");
        return 0;
    }
    return 1;
}

void gxm_report(void)
{
    struct SceClibMspaceStats pool = {0};
    uint32_t count, kilobytes, refused;

    if (!told.pictures) {
        fprintf(stderr, "picture: none drawn\n");
        return;
    }
    textures_report(&count, &kilobytes, &refused);
    sceClibMspaceMallocStats(mesh_pool, &pool);
    fprintf(stderr, "picture: %u drawn; a picture: %u draws, %u sets, %.2f ms on core 1, %.2f of it the end and the swap\n",
            told.pictures, told.draws / told.pictures, told.sets / told.pictures,
            (double)told.reading / 1000 / told.pictures, (double)told.swapping / 1000 / told.pictures);
    fprintf(stderr, "picture: %u textures made on core 1, %.2f ms each, %.2f ms a picture\n", told.made,
            told.made ? (double)told.making / 1000 / told.made : 0.0, (double)told.making / 1000 / told.pictures);
    fprintf(stderr, "picture: the CPU placed %u sprites, %u strips, %u lit models, in %u runs; %u lacking textures; %u records refused\n",
            told.sprites, told.strips, told.lights, told.runs, told.pink, scene_counts.refused);
    fprintf(stderr, "picture: %u textures, %u KB, %u refused; %u meshes, at most %u, %u KB at most; %u shaders; %u palettes; %u errors\n",
            count, kilobytes, refused, scene_counts.meshes, scene_counts.meshes_most, (unsigned)(pool.peak_in_use / 1024),
            told.shaders, told.palettes, told.errors);
    fprintf(stderr, "picture: a picture sorted %u triangles, %u cut, %.1f of them at the water, in %u batches; %.1f under %.1f shadows\n", told.sorted / told.pictures,
            told.cut / told.pictures, (double)told.through / told.pictures, told.pieces / told.pictures,
            (double)told.under / told.pictures, (double)told.shades / told.pictures);
        fprintf(stderr, "picture: of those a picture looked for what lies behind %u, in %u tests and %.2f ms, and moved %.1f\n",
            told.looked / told.pictures, told.tests / told.pictures, (double)told.behind / 1000 / told.pictures,
            (double)told.moved / told.pictures);
    fprintf(stderr, "picture: %u see-through sets hid what lay behind and drew as the opaque; %u sets a picture lay off the screen\n",
            told.hiding, told.off / told.pictures);
    fprintf(stderr, "picture: the game's core waited %.2f ms a picture\n", (double)gxm_waited / 1000 / told.pictures);
}
