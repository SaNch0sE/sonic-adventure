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

#include "cut.h"
#include "filter.h"
#include "loose.h"
#include "native.h"
#include "../sa1/controls.h"
#include "../sa1/panel.h"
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
    uint32_t runs, sorted, pieces, cut, hiding;
    uint32_t made; /* textures made on core 1 */
    unsigned long long reading, swapping, making, drawing_ms, resting;
    unsigned long long finishing; /* gxm_gpu_time's waits */
} told;

/* ---- shaders ---- */
/* the palettes come as a table in memory */
static const char vertex_source[] =
    "uniform float4 pal[6144] : BUFFER[1];\n"
    "void main(float3 at, float3 normal, float2 uv, float point,\n"
    "  uniform float4 rx, uniform float4 ry, uniform float4 rz, uniform float4 nx, uniform float4 ny,\n"
    "  uniform float4 light, uniform float4 amb, uniform float4 rows, uniform float4 pal_mul, uniform float4 pal_add,\n"
    "  uniform float4 lit, uniform float4 ofs_mul,\n"
    "  out float4 pos : POSITION, out float3 vt : TEXCOORD0, out float4 vc : TEXCOORD1, out float4 vo : TEXCOORD2) {\n"
    "  float4 p = float4(at, 1.0f);\n"
    "  float w = dot(rz, p);\n"
    "  pos = float4(dot(rx, p), dot(ry, p), 1.0f, w);\n"
    "  float d = dot(normal, light.xyz);\n"
    "  int e = int(clamp(d * 127.5f + 127.5f, 0.0f, 255.0f)) * 2;\n"
    "  float4 base = pal[int(rows.x) + e];\n"
    "  int own = rows.z != 0.0f ? 4096 + int(point) : int(rows.y) + e + 1;\n"
    "  vo = pal[own] * ofs_mul;\n"
    "  float i = clamp(amb.x + max(amb.y * d, amb.z), 0.0f, 1.0f);\n"
    "  vc = base * pal_mul + lit * i + pal_add;\n"
    "  float2 env = float2(dot(nx.xyz, normal), dot(ny.xyz, normal)) * 0.5f + 0.5f;\n"
    "  vt = float3(lerp(uv / 255.0f, env, light.w), w);\n"
    "}\n";
/* what loose.c places. its colors' bytes are blue, green, red, alpha */
static const char loose_source[] =
    "void main(float3 at, float2 uv, float4 base, float4 offset,\n"
    "  out float4 pos : POSITION, out float3 vt : TEXCOORD0, out float4 vc : TEXCOORD1, out float4 vo : TEXCOORD2) {\n"
    "  pos = float4(at.xy, 1.0f, at.z);\n"
    "  vt = float3(uv, at.z);\n"
    "  vc = base.zyxw;\n"
    "  vo = offset.zyxw;\n"
    "}\n";
static const char fragment_source[] =
    "float4 main(float3 vt : TEXCOORD0, float4 vc : TEXCOORD1, float4 vo : TEXCOORD2,\n"
    "  uniform sampler2D tex : TEXUNIT0, uniform sampler2D fogtab : TEXUNIT1,\n"
    "  uniform float4 fogcol, uniform float density) : COLOR {\n"
    "  float4 r = vc;\n"
    "#if TEXTURED\n  float4 t = tex2D(tex, vt.xy);\n"
    "#if SOLID\n  t.a = 1.0f;\n#endif\n"
    "#if DECAL\n  r = t;\n#else\n  r = t * vc;\n#endif\n"
    "#if OFFSET\n  r.rgb = saturate(r.rgb + vo.rgb);\n#endif\n"
    "#endif\n"
    "#if CUT\n  if (r.a < 0.996f) discard;\n#endif\n"
    "#if FOG == 0 || FOG == 3\n"
    "  float z = clamp(density / vt.z, 1.0f, 255.99f);\n"
    "  float e = floor(log2(z));\n"
    "  float i = e * 16.0f + (z * exp2(-e) - 1.0f) * 16.0f;\n"
    "  float f = tex2D(fogtab, float2((i + 0.5f) / 128.0f, 0.5f)).r;\n"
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
    const SceGxmProgramParameter *color, *density;
    SceGxmFragmentProgram *blend[2][65]; /* under each vertex program, by the two factors; 64: none */
    int state; /* 0 not made, 1 ready, 2 failed */
    void *uniforms; /* this picture's, once a draw needs them */
};
static struct fragment fragments[KEYS];
enum { RX, RY, RZ, NX, NY, LIGHT, AMB, ROWS_OF, PAL_MUL, PAL_ADD, LIT, OFS_MUL, UNIFORMS };
static const char *const uniform_names[UNIFORMS] = {"rx", "ry", "rz", "nx", "ny", "light", "amb", "rows", "pal_mul",
                                                    "pal_add", "lit", "ofs_mul"};
static uint32_t uniform_at[UNIFORMS]; /* the place in the shader's uniforms, in floats */
#define UNIFORM_FLOATS 96
enum { MODELS, LOOSE }; /* the vertex programs */
static const SceGxmProgram *vertex_gxp[2];
static SceGxmVertexProgram *vertex_program[2];

static void shark_says(const char *text, shark_log_level level, int line)
{
    if (level != SHARK_LOG_INFO) {
        fprintf(stderr, "shader: line %d: %s\n", line, text);
    }
}

/* a program made once is kept on the card, since making one takes 0.1 s: a mark of the sources, the screen filters' too,
 * then each one's key, size and bytes. keys KEYS and KEYS + 1 are the vertex programs, and the GXM_OTHER_PROGRAMS after
 * them gxm_program's */
#define KEPT "ux0:data/sonicadventure/shaders.bin"
#define KEPT_KEYS (KEYS + 2 + GXM_OTHER_PROGRAMS)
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
    return slot < GXM_OTHER_PROGRAMS ? program_of(KEYS + 2 + slot, source, fragment ? SHARK_FRAGMENT_SHADER : SHARK_VERTEX_SHADER)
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
    f->density = sceGxmProgramFindParameterByName(f->program, "density");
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

/* what the CPU reads of a mesh, made when it first does: video memory is slow to read */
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
    if (!copy || !(copy->vertices = malloc(mesh->vertex_count * sizeof *copy->vertices + 1)) ||
        !(copy->indices = malloc(mesh->index_count * 2 + 1))) {
        abort();
    }
    memcpy(copy->vertices, mesh->vertices, mesh->vertex_count * sizeof *copy->vertices);
    memcpy(copy->indices, mesh->indices, mesh->index_count * 2);
    mesh->held = copy;
    return copy;
}

static void mesh_gone(struct scene_mesh *mesh)
{
    struct mesh_copy *copy = mesh->held;

    if (copy) {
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
static int texture_make(const sa_cap_material *m, SceGxmTexture *out)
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
/* this picture goes to the screen filter's offscreen picture (filter.h), as wide as picture_width */
static int filtered;
static float picture_width;
static float fog_color[4], fog_density;
static SceGxmTexture fog_texture;
static const float *palette_table; /* this picture's, four floats a word */

/* what the GPU is set to for a draw */
struct look {
    SceGxmFragmentProgram *program; /* null where it can't be drawn */
    void *uniforms;
    SceGxmTexture texture;
    uint8_t textured, cull, write;
    uint32_t depth;
};
static void *uniforms_last; /* this picture's last */
/* what it is set to now, so that a draw sets what differs */
static struct {
    struct look look;
    const void *stream, *palettes, *uniforms;
    int under;
} now;
/* a meshset of the blend list, drawn once all else is */
struct set_draw {
    struct look look;
    const struct scene_mesh *mesh;
    const uint16_t *indices; /* the CPU's copy */
    const void *uniforms;
    const float *palettes;
};
#define LATER 1024
static struct set_draw later[LATER];
static uint32_t later_count;
/* what loose.c placed: its corners, the looks they are drawn in, and the runs of the opaque */
#define POINTS 36000
#define RUNS 2048
#define LOOKS 512
static struct loose_vertex points_placed[POINTS];
static uint32_t points_count;
static struct loose_look {
    sa_cap_material material;
    uint8_t fog, depth, no_write;
    struct look look;
} looks[LOOKS];
static uint32_t look_count;
static struct run {
    uint32_t first, count, look;
} runs[RUNS];
static uint32_t run_count;
/* the blend list's triangles, sorted as they are drawn: from the farthest, and as given where two are as far. the screen's
 * own sort by their depth too, as the PowerVR sorts each pixel and the PC's resolve does: a far 2D backdrop drawn last
 * would cover the see-through triangles in front of it, as Tails' windshield and the propeller's blur before the sky.
 * what is a meshset of later, whose triangle starts at index first, or under CUT at vertex first of cuts. under RUN it is
 * one of looks, and the triangle starts at point first. SCREEN marks the screen's own */
#define RUN 0x10000U
#define CUT 0x20000U
#define SCREEN 0x80000000U
#define ITEMS 24000
static struct item {
    uint32_t what, first;
    int16_t box[4]; /* where it lies on the screen: left, top, right, bottom */
    int32_t next; /* in its batch */
} items[ITEMS];
static struct order_place places[ITEMS]; /* each item's depth and its number; none takes SCREEN */
static uint32_t item_count;
/* triangles drawn by one call. a triangle joins an earlier batch of its kind where nothing between them touches it */
#define BATCHES 8192
#define BACK 32 /* how many batches it looks back over */
static struct batch {
    uint32_t what, count;
    int16_t box[4];
    int32_t first, last;
} batches[BATCHES];
/* the pieces of triangles too deep to sort whole */
#define CUTS 9000
static struct scene_vertex cuts[CUTS];
static uint32_t cut_count;

/* at is three corners in the clip space: x, y and w */
static void item_put(float z, uint32_t what, uint32_t first, const float at[3][3])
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
    item->what = what & ~SCREEN;
    item->first = first;
    places[item_count] = (struct order_place){z, item_count};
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

static void palettes_ready(void)
{
    const uint8x16_t order = {2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15};
    float *at;

    if (!palettes_new || !(at = frame_room(PALETTE_WORDS * 4 * sizeof *at))) {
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
    uint8_t *table;

    frame_used = 0;
    later_count = run_count = look_count = item_count = cut_count = points_count = 0;
    memset(&now, 0, sizeof now);
    now.under = -1;
    uniforms_last = NULL;
    for (int i = 0; i < KEYS; i++) {
        fragments[i].uniforms = NULL;
    }
    palettes_new = 1;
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
    table = frame_room(128);
    for (int i = 0; i < 128; i++) {
        table[i] = (uint8_t)(p->fog_table[i] >> 8);
    }
    sceGxmTextureInitLinear(&fog_texture, table, SCE_GXM_TEXTURE_FORMAT_U8_RRRR, 128, 1, 0);
    sceGxmTextureSetMinFilter(&fog_texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&fog_texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&fog_texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&fog_texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    color_of(fog_color, p->fog);
    fog_density = p->fog_density;
    /* 4:3 or 16:9 in the middle */
    sceGxmSetViewport(c, SCREEN_W / 2.0F, width / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(c, SCE_GXM_REGION_CLIP_OUTSIDE, (unsigned)((SCREEN_W - width) / 2), 0,
                        (unsigned)((SCREEN_W + width) / 2) - 1, SCREEN_H - 1);
    sceGxmSetFrontStencilFunc(c, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                              SCE_GXM_STENCIL_OP_KEEP, 0, 0);
    sceGxmSetFragmentTexture(c, 1, &fog_texture);
    background(p->clear);
}

/* cut: the solid pixels alone of a see-through material, drawn as the opaque are: see solid_first */
static struct look look_cut(const sa_cap_material *m, int under, uint32_t fog, uint32_t depth, int no_write, int cut)
{
    static const uint32_t depths[8] = {SCE_GXM_DEPTH_FUNC_NEVER, SCE_GXM_DEPTH_FUNC_LESS, SCE_GXM_DEPTH_FUNC_EQUAL,
        SCE_GXM_DEPTH_FUNC_LESS_EQUAL, SCE_GXM_DEPTH_FUNC_GREATER, SCE_GXM_DEPTH_FUNC_NOT_EQUAL,
        SCE_GXM_DEPTH_FUNC_GREATER_EQUAL, SCE_GXM_DEPTH_FUNC_ALWAYS};
    int blend = (m->flags & SA_MAT_BLEND) != 0 && !cut;
    struct fragment *f;
    struct look look;

    memset(&look, 0, sizeof look);
    look.textured = m->flags & SA_MAT_TEXTURE && texture_make(m, &look.texture);
    f = fragment_of((look.textured ? KEY_TEXTURE : 0) | (blend || cut ? 0 : KEY_SOLID) | (m->flags & SA_MAT_DECAL ? KEY_DECAL : 0) |
                    (m->flags & SA_MAT_OFFSET ? KEY_OFFSET : 0) | (fog & 3U) << KEY_FOG | (cut ? KEY_CUT : 0));
    look.program = f ? blended(f, under, blend, m->src, m->dst) : NULL;
    if (f && (f->color || f->density)) {
        if (!f->uniforms && (f->uniforms = frame_room(sceGxmProgramGetDefaultUniformBufferSize(f->program)))) {
            if (f->color) sceGxmSetUniformDataF(f->uniforms, f->color, 0, 4, fog_color);
            if (f->density) sceGxmSetUniformDataF(f->uniforms, f->density, 0, 1, &fog_density);
        }
        look.uniforms = f->uniforms;
    }
    look.cull = (m->flags & SA_MAT_CULL) != 0;
    look.depth = blend ? SCE_GXM_DEPTH_FUNC_GREATER_EQUAL : depths[depth & 7];
    look.depth = cut ? SCE_GXM_DEPTH_FUNC_GREATER_EQUAL : look.depth;
    look.write = !blend && !no_write;
    return look;
}

static struct look look_of(const sa_cap_material *m, int under, uint32_t fog, uint32_t depth, int no_write)
{
    return look_cut(m, under, fog, depth, no_write, 0);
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
static int hides(const sa_cap_material *m, uint32_t alpha)
{
    uint32_t width, height, format = TEXELS_565, levels, linear;
    const struct gxm_texture *t = m->flags & SA_MAT_TEXTURE ? texture_of(m->texture) : NULL;

    if (t) {
        textures_texels(t, &width, &height, &format, &levels, &linear);
    }
    return (t || !(m->flags & SA_MAT_TEXTURE)) && cut_hides(m, alpha, format);
}

/* set what differs, and draw count of indices. uniforms and palettes are the models' */
static void put(const struct look *look, int under, const void *stream, const void *uniforms_at, const void *palettes,
                const uint16_t *indices, uint32_t count)
{
    SceGxmContext *c = vita2d_get_context();
    int first = now.under < 0;

    if (!look->program || !count) {
        return;
    }
    if (now.under != under) {
        sceGxmSetVertexProgram(c, vertex_program[under]);
        now.under = under;
        now.uniforms = now.palettes = NULL;
    }
    if (first || now.look.program != look->program) {
        sceGxmSetFragmentProgram(c, look->program);
        now.look.uniforms = NULL;
    }
    if (look->uniforms && now.look.uniforms != look->uniforms) {
        sceGxmSetFragmentDefaultUniformBuffer(c, look->uniforms);
    }
    if (look->textured && (!now.look.textured || memcmp(&now.look.texture, &look->texture, sizeof look->texture) != 0)) {
        sceGxmSetFragmentTexture(c, 0, &look->texture);
    }
    if (first || now.look.cull != look->cull) {
        sceGxmSetCullMode(c, look->cull ? SCE_GXM_CULL_CW : SCE_GXM_CULL_NONE);
    }
    if (first || now.look.depth != look->depth) {
        sceGxmSetFrontDepthFunc(c, (SceGxmDepthFunc)look->depth);
    }
    if (first || now.look.write != look->write) {
        sceGxmSetFrontDepthWriteEnable(c, look->write ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED);
    }
    SceGxmTexture texture = look->textured ? look->texture : now.look.texture;
    int textured = look->textured || now.look.textured;

    now.look = *look;
    now.look.texture = texture;
    now.look.textured = (uint8_t)textured;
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

/* room for count points, or null */
static struct loose_vertex *points_room(uint32_t count)
{
    if (points_count + count > POINTS) {
        told.errors++;
        return NULL;
    }
    return &points_placed[points_count];
}

/* the place among looks of what m draws as */
static uint32_t look_at(const sa_cap_material *m, uint32_t fog, uint32_t depth, int no_write)
{
    for (uint32_t i = look_count; i-- > 0;) {
        const struct loose_look *l = &looks[i];

        if (l->material.texture == m->texture && l->material.flags == m->flags && l->material.filter == m->filter &&
            l->material.src == m->src && l->material.dst == m->dst && l->material.mip_bias == m->mip_bias && l->fog == fog &&
            l->depth == depth && l->no_write == no_write) {
            return i;
        }
    }
    if (look_count == LOOKS) {
        told.errors++;
        return 0;
    }
    looks[look_count] = (struct loose_look){*m, (uint8_t)fog, (uint8_t)depth, (uint8_t)no_write,
                                            look_of(m, LOOSE, fog, depth, no_write)};
    return look_count++;
}

/* the next count points are drawn as m: at once, or as the blend list's triangles, whose depths are zs */
static void run_add(uint32_t count, const sa_cap_material *m, uint32_t fog, uint32_t depth, int no_write, const float *zs,
                    int screen)
{
    uint32_t look;

    if (!count) {
        return;
    }
    look = look_at(m, fog, depth, no_write);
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

            item_put(zs[i / 3], (screen ? SCREEN : 0) | RUN | look, points_count + i, at);
        }
    }
    points_count += count;
}

/* farther first, those as far in the order given, the screen's last (order.c) */
static const struct order_place *places_sort(void)
{
    static struct order_place other[ITEMS];

    return order_places(places, other, item_count, SCREEN);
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

            if (one->what == item->what) {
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
            *b = (struct batch){.what = item->what, .count = 1, .first = at, .last = at};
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

static void the_rest(void)
{
    uint32_t opaque = 0, count;
    struct loose_vertex *points;
    struct scene_vertex *cut;
    uint16_t *index;

    for (uint32_t i = 0; i < run_count; i++) {
        opaque += runs[i].count;
    }
    points = points_count ? frame_room(points_count * sizeof *points) : NULL;
    cut = cut_count ? frame_room(cut_count * sizeof *cut) : NULL;
    index = opaque + item_count ? frame_room((opaque + item_count * 3) * 2) : NULL;
    if (!index || (points_count && !points) || (cut_count && !cut)) {
        return;
    }
    if (points) {
        memcpy(points, points_placed, points_count * sizeof *points);
    }
    if (cut) {
        memcpy(cut, cuts, cut_count * sizeof *cut);
    }
    for (uint32_t i = 0; i < run_count; i++) {
        for (uint32_t k = 0; k < runs[i].count; k++) {
            index[k] = (uint16_t)(runs[i].first + k);
        }
        put(&looks[runs[i].look].look, LOOSE, points, NULL, NULL, index, runs[i].count);
        index += runs[i].count;
    }
    count = batches_make(places_sort());
    for (uint32_t i = 0; i < count; i++) {
        const struct batch *b = &batches[i];
        const struct set_draw *s = b->what & RUN ? NULL : &later[b->what & ~CUT];
        uint16_t *to = index;

        for (int32_t at = b->first; at >= 0; at = items[at].next, to += 3) {
            uint32_t first = items[at].first;
            const uint16_t own[3] = {(uint16_t)first, (uint16_t)(first + 1), (uint16_t)(first + 2)};

            memcpy(to, b->what & (RUN | CUT) ? own : &s->indices[first], 6);
        }
        if (s) {
            put(&s->look, MODELS, b->what & CUT ? (const void *)cut : s->mesh->vertices, s->uniforms, s->palettes, index, b->count * 3);
        } else {
            put(&looks[b->what & ~RUN].look, LOOSE, points, NULL, NULL, index, b->count * 3);
        }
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
    struct look look;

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
    look = look_of(&plain, MODELS, 2, 7, 0);
    const void *made = uniforms_put(u);

    if (made) {
        put(&look, MODELS, corner, made, palette_table, indices, 6);
    }
}

static void place(const float u[UNIFORMS][4], const struct scene_vertex *v, float out[3])
{
    for (int i = 0; i < 3; i++) {
        const float *row = u[RX + i];

        out[i] = row[0] * v->at[0] + row[1] * v->at[1] + row[2] * v->at[2] + row[3];
    }
}

/* a see-through triangle of the next meshset of later, at its index first */
static void blend_put(const float u[UNIFORMS][4], const struct scene_vertex *a, const struct scene_vertex *b,
                      const struct scene_vertex *c, uint32_t first)
{
    static float zs[CUTS / 3];
    float at[3][3], low, high;

    place(u, a, at[0]);
    place(u, b, at[1]);
    place(u, c, at[2]);
    low = fminf(at[0][2], fminf(at[1][2], at[2][2]));
    high = fmaxf(at[0][2], fmaxf(at[1][2], at[2][2]));
    if (high <= 1.0F) {
        return; /* behind the eye */
    }
    if (cut_wanted(low, high)) {
        const struct scene_vertex corner[3] = {*a, *b, *c};
        uint32_t pieces = cut_triangle(corner, (const float(*)[3])at, &cuts[cut_count], zs, (CUTS - cut_count) / 3);

        for (uint32_t i = 0; i < pieces; i++) {
            for (int j = 0; j < 3; j++) {
                place(u, &cuts[cut_count + (uint32_t)j], at[j]);
                at[j][2] = at[j][2] > 0.99F && at[j][2] < 1.0F ? 1.0F : at[j][2]; /* cut at the near plane */
            }
            item_put(zs[i], CUT | later_count, cut_count, at);
            cut_count += 3;
        }
        told.cut++;
        return;
    }
    item_put((at[0][2] + at[1][2] + at[2][2]) / 3.0F, later_count, first, at);
}

static float point_zs[POINTS / 3]; /* the depths of the triangles about to be added */

static void on_draw_timed(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list,
                          const struct scene_shade *shade, const sa_view *v);
static void on_draw(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list, const struct scene_shade *shade,
                    const sa_view *v)
{
    unsigned long long before = sceKernelGetSystemTimeWide();

    on_draw_timed(d, mesh, list, shade, v);
    told.drawing_ms += sceKernelGetSystemTimeWide() - before;
}

static void on_draw_timed(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list,
                          const struct scene_shade *shade, const sa_view *v)
{
    const float *w = d->object_to_world, *look = v->world_to_view;
    const sa_shade *sh = &shade->shade;
    float u[UNIFORMS][4], view[3][4], light[3];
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
        for (int j = 0; j < 4; j++) {
            view[i][j] = look[i * 4] * w[j] + look[i * 4 + 1] * w[4 + j] + look[i * 4 + 2] * w[8 + j] +
                         (j == 3 ? look[i * 4 + 3] : 0.0F);
        }
        light[i] = w[i] * sh->light[0] + w[4 + i] * sh->light[1] + w[8 + i] * sh->light[2];
    }
    memset(u, 0, sizeof u);
    for (int j = 0; j < 4; j++) {
        u[RX][j] = (v->focal[0] * view[0][j] + v->center[0] * view[2][j]) / 320.0F - view[2][j];
        u[RY][j] = view[2][j] - (v->focal[1] * view[1][j] + v->center[1] * view[2][j]) / 240.0F;
        u[RZ][j] = view[2][j];
        u[NX][j] = j < 3 ? view[0][j] : 0.0F;
        u[NY][j] = j < 3 ? view[1][j] : 0.0F;
    }
    memcpy(u[LIGHT], light, sizeof light);
    u[ROWS_OF][0] = (float)(palette * 512);
    u[ROWS_OF][1] = (float)((palette + (uint32_t)specular) * 512);
    for (uint32_t i = 0; i < mesh->set_count; i++) {
        const sa_cap_material *m = &list->materials[mesh->sets[i].material];
        int blend = (m->flags & SA_MAT_BLEND) != 0, unlit = (m->flags & SA_MAT_UNLIT) != 0;
        float *mul = u[PAL_MUL], *add = u[PAL_ADD], *lit = u[LIT], *amb = u[AMB], *ofs = u[OFS_MUL];

        white = white || (m->flags & SA_MAT_WHITE) != 0;
        if (mesh->sets[i].count == 0) {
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
                run_add(count, m, sh->fog, sh->depth, no_write, point_zs, 0);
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
        uint32_t depth = sh->depth;

        if (blend && !no_write && (sh->fog & 3U) != 3 && hides(m, (uint32_t)(add[3] * 255.0F + 0.5F))) {
            solid_one = *m;
            solid_one.flags &= (uint16_t)~SA_MAT_BLEND;
            m = &solid_one;
            depth = SA_DEPTH_GEQUAL; /* nearer or level, as the blend list tests */
            blend = 0;
            told.hiding++;
        }
        struct look what = look_of(m, MODELS, sh->fog, depth, no_write);
        const void *made = uniforms_put(u);

        if (!made) {
            continue;
        }
        if (!blend) {
            put(&what, MODELS, mesh->vertices, made, palette_table, mesh->indices + mesh->sets[i].first, mesh->sets[i].count);
        } else if (later_count < LATER) {
            if (solid_first(m, sh->fog) && !no_write) {
                struct look solid = look_cut(m, MODELS, sh->fog, sh->depth, 0, 1);

                put(&solid, MODELS, mesh->vertices, made, palette_table, mesh->indices + mesh->sets[i].first,
                    mesh->sets[i].count);
            }
            const struct mesh_copy *copy = copy_of(mesh);

            for (uint32_t k = mesh->sets[i].first, over = k + mesh->sets[i].count; k < over; k += 3) {
                blend_put(u, &copy->vertices[copy->indices[k]], &copy->vertices[copy->indices[k + 1]],
                          &copy->vertices[copy->indices[k + 2]], k);
            }
            later[later_count++] = (struct set_draw){what, mesh, copy->indices, made, palette_table};
        } else {
            told.errors++;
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

static void on_end(const sa_cap_end *e)
{
    unsigned long long before;

    (void)e;
    if (!drawing) {
        return;
    }
    before = sceKernelGetSystemTimeWide();
    the_rest();
    told.resting += sceKernelGetSystemTimeWide() - before;
    before = sceKernelGetSystemTimeWide();
    vita2d_end_drawing();
    if (filtered) {
        vita2d_start_drawing();
        filter_present((SCREEN_W - picture_width) / 2.0F, picture_width, NULL);
        vita2d_end_drawing();
    }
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

/* the tabs, as "Display | Graphics", the shown one white, from x along the line at y. right: x is where they end */
static void tab_bar(const struct panel_view *view, int x, int y, int right)
{
    static const char sep[] = " | ";
    const float size = 1.1F;
    int wide = 0;

    for (int t = 0; t < view->tabs; t++) {
        wide += vita2d_pgf_text_width(panel_font, size, view->tab_name[t]);
        wide += t ? vita2d_pgf_text_width(panel_font, size, sep) : 0;
    }
    if (right) {
        x -= wide;
    }
    for (int t = 0; t < view->tabs; t++) {
        if (t) {
            vita2d_pgf_draw_text(panel_font, x, y, 0xff808080U, size, sep);
            x += vita2d_pgf_text_width(panel_font, size, sep);
        }
        vita2d_pgf_draw_text(panel_font, x, y, t == view->tab ? 0xffffffffU : 0xff808080U, size, view->tab_name[t]);
        x += vita2d_pgf_text_width(panel_font, size, view->tab_name[t]);
    }
}

/* a row's value between its arrows, the left arrow's tip at x */
static void row_value(const char *value, int x, int y, int at, unsigned color)
{
    const int w = vita2d_pgf_text_width(panel_font, 1.1F, value);

    vita2d_pgf_draw_text(panel_font, x + 24, y, color, 1.1F, value);
    if (at) {
        arrow((float)x, y - 8.0F, -1, color);
        arrow((float)(x + 48 + w), y - 8.0F, 1, color);
    }
}

/* the Display and Debug tabs, and the panel without tabs: the box in the middle, taller past two rows */
static void display_box(const struct panel_view *view)
{
    const int height = BOX_H + (view->rows > 2 ? (view->rows - 2) * 36 : 0);
    const float left = (SCREEN_W - BOX_W) / 2.0F, top = (SCREEN_H - height) / 2.0F;

    vita2d_draw_rectangle(left, top, BOX_W, height, 0xe6000000U); /* black, 90% */
    vita2d_pgf_draw_text(panel_font, (int)left + 28, (int)top + 44, 0xffffffffU, 1.4F, view->title);
    if (view->tabs > 1) {
        tab_bar(view, (int)(left + BOX_W) - 28, (int)top + 44, 1);
    }
    for (int i = 0; i < view->rows && i < PANEL_ROWS; i++) {
        const int y = (int)top + 100 + i * 36;
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U; /* yellow on the cursor's row */

        vita2d_pgf_draw_text(panel_font, (int)left + 40, y, color, 1.1F, view->label[i]);
        if (view->value[i]) {
            row_value(view->value[i], (int)left + 300, y, at && !view->fixed[i], color);
        }
    }
    if (view->hint) {
        vita2d_pgf_draw_text(panel_font, (int)left + 28, (int)(top + height) - 20, 0xffa0a0a0U, 0.9F, view->hint);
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
    vita2d_pgf_draw_text(panel_font, left, 44, 0xffffffffU, 1.4F, view->title);
    tab_bar(view, left, 84, 0);
    for (int i = 0; i < view->rows && i < PANEL_ROWS; i++) {
        const int row_y = 136 + i * SIDE_ROW;
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U;

        vita2d_pgf_draw_text(panel_font, left, row_y, color, 1.1F, view->label[i]);
        if (view->value[i]) {
            const int w = vita2d_pgf_text_width(panel_font, 1.1F, view->value[i]);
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
            if (vita2d_pgf_text_width(panel_font, 0.9F, line) <= right - left) {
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
        vita2d_pgf_draw_text(panel_font, left, y, 0xffa0a0a0U, 0.9F, line);
    }
}

/* ---- the Controls tab: a row for each Dreamcast button, a column for each of the Vita's inputs ---- */
#define GRID_W 880
#define GRID_H 456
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

    vita2d_pgf_draw_text(panel_font, (int)(x - vita2d_pgf_text_width(panel_font, size, text) / 2.0F), (int)y + 7,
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
    vita2d_pgf_draw_text(panel_font, (int)left + 28, (int)top + 44, 0xffffffffU, 1.4F, view->title);
    tab_bar(view, (int)(left + GRID_W) - 28, (int)top + 44, 1);
    for (int i = 0; i < view->rows; i++) {
        const float y = top + 92.0F + (float)(i * GRID_ROW);
        const int at = i == view->cursor;
        const unsigned color = at ? 0xff40d0ffU : 0xffc0c0c0U;

        if (i >= CONTROLS) {
            vita2d_pgf_draw_text(panel_font, (int)left + 40, (int)y + 8, color, 1.1F, view->label[i]);
            continue;
        }
        control_icon(i, left + 54.0F, y);
        vita2d_pgf_draw_text(panel_font, (int)left + 86, (int)y + 8, color, 1.1F, view->label[i]);
        for (int input = 0; input < INPUTS; input++) {
            const float x = left + 296.0F + (float)(input * CELL);
            const int lit = view->controls->to[input] == i;

            if (lit) {
                vita2d_draw_rectangle(x - 25.0F, y - 20.0F, 50.0F, 40.0F, 0xff504038U);
            }
            if (at && input == view->column) {
                outline(x, y, 25.0F, 20.0F, 0xff40d0ffU);
            }
            input_icon(input, x, y, lit);
        }
    }
    vita2d_pgf_draw_text(panel_font, (int)left + 28, (int)(top + GRID_H) - 20, 0xffa0a0a0U, 0.9F, view->hint);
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
    if (graphics) {
        graphics_box(view);
    } else if (view->page == PAGE_CONTROLS) {
        controls_box(view);
    } else {
        display_box(view);
    }
    vita2d_end_drawing();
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
static const struct part loose_parts[4] = {{"at", offsetof(struct loose_vertex, at), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3},
                                           {"uv", offsetof(struct loose_vertex, uv), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2},
                                           {"base", offsetof(struct loose_vertex, base), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4},
                                           {"offset", offsetof(struct loose_vertex, offset), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4}};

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
    shark_install_log_cb(shark_says);
    shark_set_warnings_level(SHARK_WARN_SILENT);
    if ((result = shark_init(NULL)) < 0) {
        fprintf(stderr, "gxm: no shader compiler (ur0:data/libshacccg.suprx): %#x\n", (unsigned)result);
        return 0;
    }
    kept_read();
    if (!vertex_make(MODELS, vertex_source, model_parts, 4, sizeof(struct scene_vertex)) ||
        !vertex_make(LOOSE, loose_source, loose_parts, 4, sizeof(struct loose_vertex))) {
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
    fprintf(stderr, "picture: a picture sorted %u triangles, %u cut, in %u batches\n", told.sorted / told.pictures, told.cut / told.pictures,
            told.pieces / told.pictures);
    fprintf(stderr, "picture: %u see-through sets hid what lay behind and drew as the opaque\n", told.hiding);
    fprintf(stderr, "picture: the game's core waited %.2f ms a picture\n", (double)gxm_waited / 1000 / told.pictures);
}
