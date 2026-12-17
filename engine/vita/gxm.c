/* the picture. the rules of shading, fog, depth and blending are engine/pc/scene.cpp's and engine/pc/shaders'. the GPU
 * places and lights a model by its vertex shader; a mesh stays in video memory as long as the records name it.
 *
 * depth is 1/z, as the PowerVR compares it, and larger is nearer */
#include "gxm.h"

#include <arm_neon.h>
#include <malloc.h>
#include <math.h>
#include <psp2/gxm.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>
#include <vitashark.h>

#include "cut.h"
#include "loose.h"
#include "native.h"
#include "scene.h"
#include "texels.h"

#define SCREEN_W 960
#define SCREEN_H 544
#define MESH_POOL (24U << 20)
#define FRAMES 4 /* pictures whose memory the GPU may still read */
#define FRAME_BYTES (2U << 20) /* each picture's own: fog, palettes, what the CPU places */
#define PALETTE_WORDS (SA_PALETTES * SA_PALETTE_ENTRIES * 2 + SA_UNLIT_OFFSETS)

unsigned long long gxm_waited;

static struct {
    uint32_t pictures, draws, sets, shaders, errors, palettes;
    uint32_t lights, sprites, strips, pink; /* the CPU's, and sets whose texture is lacking */
    uint32_t runs, sorted, pieces, cut;
    unsigned long long reading, swapping;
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

enum { KEY_TEXTURE = 1, KEY_SOLID = 2, KEY_DECAL = 4, KEY_OFFSET = 8, KEY_FOG = 4 /* its shift */, KEYS = 64 };
struct fragment {
    const SceGxmProgram *program;
    SceGxmShaderPatcherId id;
    const SceGxmProgramParameter *color, *density;
    SceGxmFragmentProgram *blend[2][65]; /* under each vertex program, by the two factors; 64: none */
    int state; /* 0 not made, 1 ready, 2 failed */
};
static struct fragment fragments[KEYS];
enum { RX, RY, RZ, NX, NY, LIGHT, AMB, ROWS_OF, PAL_MUL, PAL_ADD, LIT, OFS_MUL, UNIFORMS };
static const char *const uniform_names[UNIFORMS] = {"rx", "ry", "rz", "nx", "ny", "light", "amb", "rows", "pal_mul",
                                                    "pal_add", "lit", "ofs_mul"};
static const SceGxmProgramParameter *uniforms[UNIFORMS];
enum { MODELS, LOOSE }; /* the vertex programs */
static const SceGxmProgram *vertex_gxp[2];
static SceGxmVertexProgram *vertex_program[2];

static void shark_says(const char *text, shark_log_level level, int line)
{
    if (level != SHARK_LOG_INFO) {
        fprintf(stderr, "shader: line %d: %s\n", line, text);
    }
}

/* a program made once is kept on the card, since making one takes 0.1 s: a mark of the source, then each one's key, size
 * and bytes. keys KEYS and KEYS + 1 are the
 * vertex programs */
#define KEPT "ux0:data/sonicnative/shaders.bin"
static const SceGxmProgram *kept[KEYS + 2];

static uint32_t source_mark(void)
{
    uint32_t mark = 2166136261U;

    for (const char *c = vertex_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    for (const char *c = loose_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    for (const char *c = fragment_source; *c; c++) mark = (mark ^ (uint8_t)*c) * 16777619U;
    return mark;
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

        bad = head[0] > KEYS + 1 || head[1] < 64 || head[1] > 0x10000 || !(p = memalign(16, head[1])) ||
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

static struct fragment *fragment_of(uint32_t key)
{
    struct fragment *f = &fragments[key];
    static char source[2400];

    if (f->state) {
        return f->state == 1 ? f : NULL;
    }
    f->state = 2;
    snprintf(source, sizeof source, "#define TEXTURED %d\n#define SOLID %d\n#define DECAL %d\n#define OFFSET %d\n#define FOG %u\n%s",
             (key & KEY_TEXTURE) != 0, (key & KEY_SOLID) != 0, (key & KEY_DECAL) != 0, (key & KEY_OFFSET) != 0,
             (unsigned)(key >> KEY_FOG), fragment_source);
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

static void *gpu_memory(const char *name, SceKernelMemBlockType type, uint32_t size)
{
    void *at = NULL;
    int block = sceKernelAllocMemBlock(name, type, size, NULL);

    if (block < 0 || sceKernelGetMemBlockBase(block, &at) < 0 || sceGxmMapMemory(at, size, SCE_GXM_MEMORY_ATTRIB_READ) < 0) {
        fprintf(stderr, "gxm: no memory for %s: %#x\n", name, (unsigned)block);
        return NULL;
    }
    return at;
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
    float (*middle)[3]; /* each meshset's */
};

static const struct mesh_copy *copy_of(struct scene_mesh *mesh)
{
    struct mesh_copy *copy = mesh->held;

    if (copy) {
        return copy;
    }
    copy = calloc(1, sizeof *copy);
    if (!copy || !(copy->vertices = malloc(mesh->vertex_count * sizeof *copy->vertices + 1)) ||
        !(copy->indices = malloc(mesh->index_count * 2 + 1)) || !(copy->middle = calloc(mesh->set_count + 1, sizeof *copy->middle))) {
        abort();
    }
    memcpy(copy->vertices, mesh->vertices, mesh->vertex_count * sizeof *copy->vertices);
    memcpy(copy->indices, mesh->indices, mesh->index_count * 2);
    for (uint32_t i = 0; i < mesh->set_count; i++) {
        float low[3] = {1e30F, 1e30F, 1e30F}, high[3] = {-1e30F, -1e30F, -1e30F};

        for (uint32_t k = 0; k < mesh->sets[i].count; k++) {
            const float *at = copy->vertices[copy->indices[mesh->sets[i].first + k]].at;

            for (int j = 0; j < 3; j++) {
                low[j] = at[j] < low[j] ? at[j] : low[j];
                high[j] = at[j] > high[j] ? at[j] : high[j];
            }
        }
        for (int j = 0; j < 3; j++) {
            copy->middle[i][j] = (low[j] + high[j]) * 0.5F;
        }
    }
    mesh->held = copy;
    return copy;
}

static void mesh_gone(struct scene_mesh *mesh)
{
    struct mesh_copy *copy = mesh->held;

    if (copy) {
        free(copy->vertices);
        free(copy->indices);
        free(copy->middle);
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
        named[at].texture = textures_make(named[at].texels, named[at].bytes);
        free(named[at].texels);
        named[at].texels = NULL;
    }
    return named[at].texture;
}

static int bind_texture(const sa_cap_material *m)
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
    sceGxmSetFragmentTexture(vita2d_get_context(), 0, &t);
    return 1;
}

/* ---- a picture ---- */
static uint32_t palette_words[PALETTE_WORDS];
static int palettes_new, drawing, program_now; /* the vertex program set */
static float fog_color[4], fog_density;
static SceGxmTexture fog_texture;
static const float *palette_table; /* this picture's, four floats a word */

/* a meshset as it will be drawn */
struct set_draw {
    const struct scene_mesh *mesh;
    const uint16_t *indices; /* the CPU's copy */
    float u[UNIFORMS][4];
    sa_cap_material material;
    const float *palettes;
    uint8_t mode_fog, depth, no_write;
};
/* the blend list's meshsets, drawn once all else is */
#define LATER 1024
static struct set_draw later[LATER];
static uint32_t later_count;
/* what loose.c placed: triangles in one array, and the runs of it that one state draws */
#define POINTS 36000
#define RUNS 4096
static struct loose_vertex points_placed[POINTS];
static uint32_t points_count;
struct run {
    uint32_t first, count;
    sa_cap_material material;
    uint8_t fog, depth, no_write;
};
static struct run runs[RUNS];
static uint32_t run_count;
/* the blend list's triangles, sorted as they are drawn: from the farthest, the screen's own last, and as given where two
 * are as far. what is a meshset of later, whose triangle starts at index first, or of cuts under CUT, or RUN and one of
 * runs. SCREEN is the
 * highest bit, so it orders what it marks behind the rest */
#define RUN 0x10000U
#define CUT 0x20000U
#define SCREEN 0x80000000U
#define ITEMS 24000
static struct item {
    float z;
    uint32_t what, first;
} items[ITEMS];
static uint32_t item_count, item_indices;
/* the pieces of triangles too deep to sort whole */
#define CUTS 9000
static struct scene_vertex cuts[CUTS];
static uint32_t cut_count;

static void item_put(float z, uint32_t what, uint32_t first)
{
    if (item_count == ITEMS) {
        told.errors++;
        return;
    }
    items[item_count++] = (struct item){z, what, first};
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
    const float width = SCREEN_H * 4.0F / 3.0F;
    SceGxmContext *c;
    uint8_t *table;

    frame_used = 0;
    later_count = run_count = item_count = item_indices = cut_count = points_count = 0;
    program_now = -1;
    palettes_new = 1;
    vita2d_set_clear_color(0xff000000U | (p->clear & 0xff) << 16 | (p->clear & 0xff00) | (p->clear >> 16 & 0xff));
    vita2d_start_drawing();
    vita2d_clear_screen();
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
    /* 4:3 in the middle */
    sceGxmSetViewport(c, SCREEN_W / 2.0F, width / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.0F, 1.0F);
    sceGxmSetRegionClip(c, SCE_GXM_REGION_CLIP_OUTSIDE, (unsigned)((SCREEN_W - width) / 2), 0,
                        (unsigned)((SCREEN_W + width) / 2) - 1, SCREEN_H - 1);
    sceGxmSetFrontStencilFunc(c, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                              SCE_GXM_STENCIL_OP_KEEP, 0, 0);
    sceGxmSetFragmentTexture(c, 1, &fog_texture);
    background(p->clear);
}

/* set the state for a draw of m. 0 where it can't be drawn */
static int state_put(const sa_cap_material *m, int under, uint32_t fog, uint32_t depth, int no_write)
{
    static const SceGxmDepthFunc depths[8] = {SCE_GXM_DEPTH_FUNC_NEVER, SCE_GXM_DEPTH_FUNC_LESS, SCE_GXM_DEPTH_FUNC_EQUAL,
        SCE_GXM_DEPTH_FUNC_LESS_EQUAL, SCE_GXM_DEPTH_FUNC_GREATER, SCE_GXM_DEPTH_FUNC_NOT_EQUAL,
        SCE_GXM_DEPTH_FUNC_GREATER_EQUAL, SCE_GXM_DEPTH_FUNC_ALWAYS};
    SceGxmContext *c = vita2d_get_context();
    int blend = (m->flags & SA_MAT_BLEND) != 0;
    int textured = (m->flags & SA_MAT_TEXTURE) != 0 && bind_texture(m);
    struct fragment *f = fragment_of((textured ? KEY_TEXTURE : 0) | (blend ? 0 : KEY_SOLID) |
                                     (m->flags & SA_MAT_DECAL ? KEY_DECAL : 0) | (m->flags & SA_MAT_OFFSET ? KEY_OFFSET : 0) |
                                     (fog & 3U) << KEY_FOG);
    SceGxmFragmentProgram *program = f ? blended(f, under, blend, m->src, m->dst) : NULL;
    void *buffer = NULL;

    if (!program) {
        return 0;
    }
    if (program_now != under) {
        sceGxmSetVertexProgram(c, vertex_program[under]);
        program_now = under;
    }
    sceGxmSetFragmentProgram(c, program);
    if ((f->color || f->density) && sceGxmReserveFragmentDefaultUniformBuffer(c, &buffer) >= 0 && buffer) {
        if (f->color) sceGxmSetUniformDataF(buffer, f->color, 0, 4, fog_color);
        if (f->density) sceGxmSetUniformDataF(buffer, f->density, 0, 1, &fog_density);
    }
    sceGxmSetCullMode(c, m->flags & SA_MAT_CULL ? SCE_GXM_CULL_CW : SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(c, blend ? SCE_GXM_DEPTH_FUNC_GREATER_EQUAL : depths[depth & 7]);
    sceGxmSetFrontDepthWriteEnable(c, blend || no_write ? SCE_GXM_DEPTH_WRITE_DISABLED : SCE_GXM_DEPTH_WRITE_ENABLED);
    return 1;
}

static void set_put(const struct set_draw *s, const struct scene_vertex *vertices, const uint16_t *indices, uint32_t count)
{
    SceGxmContext *c = vita2d_get_context();
    void *buffer = NULL;

    if (!state_put(&s->material, MODELS, s->mode_fog, s->depth, s->no_write)) {
        return;
    }
    if (sceGxmReserveVertexDefaultUniformBuffer(c, &buffer) >= 0 && buffer) {
        for (int i = 0; i < UNIFORMS; i++) {
            if (uniforms[i]) {
                sceGxmSetUniformDataF(buffer, uniforms[i], 0, 4, s->u[i]);
            }
        }
    }
    sceGxmSetVertexUniformBuffer(c, 1, s->palettes);
    sceGxmSetVertexStream(c, 0, vertices);
    if (sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, count) < 0) {
        told.errors++;
    }
    told.sets++;
}

/* ---- runs of placed triangles ---- */
static int runs_join(const struct run *a, const struct run *b)
{
    return a->fog == b->fog && a->depth == b->depth && a->no_write == b->no_write && a->material.texture == b->material.texture &&
           a->material.flags == b->material.flags && a->material.filter == b->material.filter &&
           a->material.src == b->material.src && a->material.dst == b->material.dst && a->material.mip_bias == b->material.mip_bias;
}

/* draw the points from first, as many as follow, which next had gathered */
static struct run gathered;
static struct loose_vertex *gather_at;

static void gathered_put(void)
{
    SceGxmContext *c = vita2d_get_context();

    if (gathered.count && state_put(&gathered.material, LOOSE, gathered.fog, gathered.depth, gathered.no_write)) {
        sceGxmSetVertexStream(c, 0, gather_at);
        if (sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, vita2d_get_linear_indices(), gathered.count) < 0) {
            told.errors++;
        }
        told.runs++;
    }
    gather_at += gathered.count;
    gathered.count = 0;
}

static void run_put(const struct run *r)
{
    if (gathered.count && (!runs_join(&gathered, r) || gathered.count + r->count > 60000)) {
        gathered_put();
    }
    if (!gathered.count) {
        gathered = *r;
        gathered.count = 0;
    }
    memcpy(gather_at + gathered.count, &points_placed[r->first], r->count * sizeof *gather_at);
    gathered.count += r->count;
}

/* room for count points, or null */
static struct loose_vertex *points_room(uint32_t count)
{
    if (points_count + count > POINTS || run_count == RUNS) {
        told.errors++;
        return NULL;
    }
    return &points_placed[points_count];
}

/* the next count points are a run of m, which goes to the blend list where m blends */
static void run_add(uint32_t count, const sa_cap_material *m, uint32_t fog, uint32_t depth, int no_write, float z, int screen)
{
    if (!count) {
        return;
    }
    if (run_count == RUNS) {
        told.errors++;
        return;
    }
    runs[run_count] = (struct run){points_count, count, *m, (uint8_t)fog, (uint8_t)depth, (uint8_t)no_write};
    points_count += count;
    if (m->flags & SA_MAT_BLEND) {
        item_put(z, (screen ? SCREEN : 0) | RUN | run_count, 0);
    }
    run_count++;
}

/* farther first. merge sort, which keeps the order given of those as far */
static int goes_before(const struct item *a, const struct item *b)
{
    return (a->what ^ b->what) & SCREEN ? (b->what & SCREEN) != 0 : a->z >= b->z;
}

static void items_sort(void)
{
    static struct item other[ITEMS];
    struct item *from = items, *to = other;

    for (uint32_t w = 1; w < item_count; w *= 2) {
        for (uint32_t at = 0; at < item_count; at += 2 * w) {
            uint32_t a = at, a_end = at + w < item_count ? at + w : item_count;
            uint32_t b = a_end, b_end = at + 2 * w < item_count ? at + 2 * w : item_count;

            for (uint32_t k = at; k < b_end; k++) {
                to[k] = b >= b_end || (a < a_end && goes_before(&from[a], &from[b])) ? from[a++] : from[b++];
            }
        }
        struct item *swap = from;

        from = to;
        to = swap;
    }
    if (from != items) {
        memcpy(items, from, item_count * sizeof *items);
    }
}

static void the_rest(void)
{
    gathered.count = 0;
    gather_at = points_count ? frame_room(points_count * sizeof *gather_at) : NULL;
    if (gather_at) {
        for (uint32_t i = 0; i < run_count; i++) {
            if (!(runs[i].material.flags & SA_MAT_BLEND)) {
                run_put(&runs[i]);
            }
        }
        gathered_put();
    }
    items_sort();
    uint16_t *index = item_indices ? frame_room(item_indices * 2) : NULL;
    struct scene_vertex *cut = cut_count ? frame_room(cut_count * sizeof *cut) : NULL;

    if (cut) {
        memcpy(cut, cuts, cut_count * sizeof *cut);
    }

    for (uint32_t i = 0; i < item_count;) {
        uint32_t what = items[i].what & ~SCREEN, count = 0;

        if (what & RUN) {
            if (gather_at) {
                run_put(&runs[what & ~RUN]);
            }
            i++;
            continue;
        }
        gathered_put();
        for (; i < item_count && items[i].what == what; i++) {
            uint32_t first = items[i].first;

            if (index && what & CUT && cut) {
                const uint16_t own[3] = {(uint16_t)first, (uint16_t)(first + 1), (uint16_t)(first + 2)};

                memcpy(index + count, own, 6);
                count += 3;
            } else if (index && !(what & CUT)) {
                memcpy(index + count, &later[what].indices[first], 6);
                count += 3;
            }
        }
        if (count) {
            const struct set_draw *s = &later[what & ~CUT];

            set_put(s, what & CUT ? cut : s->mesh->vertices, index, count);
            index += count;
            told.pieces++;
        }
    }
    told.sorted += item_count;
    gathered_put();
}

/* the background, behind everything. the GPU's depth starts at its nearest here, and this sets it to the farthest */
static void background(uint32_t color)
{
    static const uint16_t order[6] = {0, 1, 2, 2, 1, 3};
    const float away = 1e6F;
    struct scene_vertex *corner = frame_room(4 * sizeof *corner);
    uint16_t *indices = frame_room(sizeof order);
    struct set_draw s;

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
    memset(&s, 0, sizeof s);
    s.palettes = palette_table;
    s.mode_fog = 2;
    s.depth = 7;
    s.u[RX][0] = s.u[RY][1] = s.u[RZ][3] = away;
    color_of(s.u[PAL_ADD], color | 0xff000000U);
    set_put(&s, corner, indices, 6);
}

static void on_draw(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list, const struct scene_shade *shade,
                    const sa_view *v)
{
    const float *w = d->object_to_world, *look = v->world_to_view;
    const sa_shade *sh = &shade->shade;
    struct set_draw s;
    float view[3][4], light[3];
    int white = 0, specular = (list->materials[0].flags & SA_MAT_SPECULAR) != 0;
    uint32_t palette = sh->palette & 7;

    if (!drawing) {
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
    memset(&s, 0, sizeof s);
    s.mesh = mesh;
    s.palettes = palette_table;
    s.mode_fog = sh->fog;
    s.depth = sh->depth;
    s.no_write = (sh->flags & SA_SHADE_NO_DEPTH_WRITE) != 0;
    for (int j = 0; j < 4; j++) {
        s.u[RX][j] = (v->focal[0] * view[0][j] + v->center[0] * view[2][j]) / 320.0F - view[2][j];
        s.u[RY][j] = view[2][j] - (v->focal[1] * view[1][j] + v->center[1] * view[2][j]) / 240.0F;
        s.u[RZ][j] = view[2][j];
        s.u[NX][j] = j < 3 ? view[0][j] : 0.0F;
        s.u[NY][j] = j < 3 ? view[1][j] : 0.0F;
    }
    memcpy(s.u[LIGHT], light, sizeof light);
    s.u[ROWS_OF][0] = (float)(palette * 512);
    s.u[ROWS_OF][1] = (float)((palette + (uint32_t)specular) * 512);
    for (uint32_t i = 0; i < mesh->set_count; i++) {
        const sa_cap_material *m = &list->materials[mesh->sets[i].material];
        int blend = (m->flags & SA_MAT_BLEND) != 0, unlit = (m->flags & SA_MAT_UNLIT) != 0;
        float *mul = s.u[PAL_MUL], *add = s.u[PAL_ADD], *lit = s.u[LIT], *amb = s.u[AMB], *ofs = s.u[OFS_MUL];

        white = white || (m->flags & SA_MAT_WHITE) != 0;
        if (mesh->sets[i].count == 0) {
            continue;
        }
        if (sh->mode == SA_SHADE_LIGHTS) {
            const struct mesh_copy *copy = copy_of(mesh);
            const float *at = copy->middle[i];
            float z = view[2][0] * at[0] + view[2][1] * at[1] + view[2][2] * at[2] + view[2][3];
            struct loose_vertex *to = points_room(mesh->sets[i].count);

            if (to) {
                loose_lit(d, copy->vertices, copy->indices + mesh->sets[i].first, mesh->sets[i].count, m, shade->lights, v, to);
                run_add(mesh->sets[i].count, m, sh->fog, sh->depth, s.no_write, z, 0);
            }
            continue;
        }
        for (int j = 0; j < 4; j++) {
            mul[j] = add[j] = lit[j] = amb[j] = ofs[j] = 0.0F;
        }
        s.u[ROWS_OF][2] = 0.0F;
        s.u[LIGHT][3] = m->flags & SA_MAT_ENV ? 1.0F : 0.0F;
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
                s.u[ROWS_OF][2] = 1.0F;
                ofs[0] = ofs[1] = ofs[2] = ofs[3] = 1.0F;
            } else if (mesh->has_normals) {
                ofs[0] = ofs[1] = ofs[2] = ofs[3] = 1.0F;
            }
        }
        s.material = *m;
        if (!blend) {
            set_put(&s, mesh->vertices, mesh->indices + mesh->sets[i].first, mesh->sets[i].count);
        } else if (later_count < LATER) {
            const struct mesh_copy *copy = copy_of(mesh);

            s.indices = copy->indices;
            for (uint32_t k = mesh->sets[i].first, over = k + mesh->sets[i].count; k < over; k += 3) {
                const float *a = copy->vertices[copy->indices[k]].at, *b = copy->vertices[copy->indices[k + 1]].at;
                const float *c = copy->vertices[copy->indices[k + 2]].at;

                const float deep[3] = {view[2][0] * a[0] + view[2][1] * a[1] + view[2][2] * a[2] + view[2][3],
                                       view[2][0] * b[0] + view[2][1] * b[1] + view[2][2] * b[2] + view[2][3],
                                       view[2][0] * c[0] + view[2][1] * c[1] + view[2][2] * c[2] + view[2][3]};
                float low = fminf(deep[0], fminf(deep[1], deep[2])), high = fmaxf(deep[0], fmaxf(deep[1], deep[2]));

                if (high <= 1.0F) {
                    continue;
                }
                item_indices += 3;
                if (cut_wanted(low, high)) {
                    static float zs[CUTS / 3];
                    const struct scene_vertex corner[3] = {copy->vertices[copy->indices[k]], copy->vertices[copy->indices[k + 1]],
                                                           copy->vertices[copy->indices[k + 2]]};
                    uint32_t pieces = cut_triangle(corner, deep, &cuts[cut_count], zs, (CUTS - cut_count) / 3);

                    for (uint32_t piece = 0; piece < pieces; piece++) {
                        item_put(zs[piece], CUT | later_count, cut_count + piece * 3);
                    }
                    cut_count += pieces * 3;
                    item_indices += pieces * 3;
                    told.cut++;
                    continue;
                }
                item_put((deep[0] + deep[1] + deep[2]) / 3.0F, later_count, k);
            }
            later[later_count++] = s;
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
        run_add(loose_sprite(s, v, to, &z), &m, s->fog, s->depth, 0, z, (s->flags & SA_SPRITE_SCREEN) != 0);
        told.sprites++;
    }
}

static void on_triangles(const sa_triangles *t, const sa_point *p, uint32_t n, const sa_view *v)
{
    static float zs[POINTS / 3];
    uint32_t count = loose_room(t);
    struct loose_vertex *to = drawing && sa_triangles_points(t->form, t->count) <= n ? points_room(count) : NULL;
    sa_cap_material m = material_of((uint32_t)t->texture, t->flags & SA_TRIANGLES_TEXTURE, t->flags & SA_TRIANGLES_BLEND, t->src,
                                    t->dst, t->filter);
    int screen = (t->flags & SA_TRIANGLES_SCREEN) != 0;

    if (!to) {
        return;
    }
    count = loose_triangles(t, p, v, to, zs);
    told.strips++;
    if (!(m.flags & SA_MAT_BLEND)) {
        run_add(count, &m, t->fog, t->depth, 0, 0.0F, screen);
        return;
    }
    for (uint32_t i = 0; i < count / 3; i++) {
        run_add(3, &m, t->fog, t->depth, 0, zs[i], screen);
    }
}

static void on_end(const sa_cap_end *e)
{
    unsigned long long before;

    (void)e;
    if (!drawing) {
        return;
    }
    the_rest();
    before = sceKernelGetSystemTimeWide();
    vita2d_end_drawing();
    vita2d_swap_buffers();
    told.swapping += sceKernelGetSystemTimeWide() - before;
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

void gxm_wait(void)
{
    SceUInt second = 1000000;

    if (taken > 0 && sceKernelWaitSema(taken, 2, &second) >= 0) {
        sceKernelSignalSema(taken, 2);
    }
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
        told.reading += sceKernelGetSystemTimeWide() - before;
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
        uniforms[i] = sceGxmProgramFindParameterByName(vertex_gxp[MODELS], uniform_names[i]);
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
    fprintf(stderr, "picture: the CPU placed %u sprites, %u strips, %u lit models, in %u runs; %u lacking textures; %u records refused\n",
            told.sprites, told.strips, told.lights, told.runs, told.pink, scene_counts.refused);
    fprintf(stderr, "picture: %u textures, %u KB, %u refused; %u meshes, at most %u, %u KB at most; %u shaders; %u palettes; %u errors\n",
            count, kilobytes, refused, scene_counts.meshes, scene_counts.meshes_most, (unsigned)(pool.peak_in_use / 1024),
            told.shaders, told.palettes, told.errors);
    fprintf(stderr, "picture: a picture sorted %u triangles, %u cut, in %u pieces of models\n", told.sorted / told.pictures, told.cut / told.pictures,
            told.pieces / told.pictures);
    fprintf(stderr, "picture: the game's core waited %.2f ms a picture\n", (double)gxm_waited / 1000 / told.pictures);
}
