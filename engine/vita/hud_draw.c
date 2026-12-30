/* the panels over the game: the VMU's screen and a Chao's numbers, laid on the finished picture. in 4:3 they lie in the
 * black bars, and in 16:9 over the picture's sides. they are drawn after the screen filter, so they stay sharp */
#include "hud_draw.h"

#include <stdio.h>
#include <string.h>
#include <vita2d.h>

#include "../sa1/hud_page.h"
#include "gxm.h"

#define SCREEN_W 960
#define SCREEN_H 544
#define SLOTS 4 /* as many as the pictures the GPU may still read: a change goes to the next one */
#define PAPER 150 /* how solid the VMU's unlit pixels are over a picture */

/* vita2d's own, which its header leaves out: the program of a plain texture */
extern SceGxmVertexProgram *_vita2d_textureVertexProgram;
extern SceGxmFragmentProgram *_vita2d_textureFragmentProgram;
extern const SceGxmProgramParameter *_vita2d_textureWvpParam;
extern float _vita2d_ortho_matrix[4 * 4];

enum { SKILLS, LIKES, SCREEN, PIECES };
struct slot {
    uint32_t page[2][HUD_PAGE_H][HUD_PAGE_W];
    uint32_t screen[VMU_W * VMU_H];
};
static struct slot *slots;
static struct {
    SceGxmTexture texture[SLOTS];
    int at; /* the slot in use, or -1 */
} piece[PIECES] = {{.at = -1}, {.at = -1}, {.at = -1}};
static struct chao_stats page_chao;
static struct {
    uint32_t count;
    int color;
    unsigned paper;
} screen_of;

static void texture_of(SceGxmTexture *t, const void *at, int width, int height)
{
    sceGxmTextureInitLinear(t, at, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, (unsigned)width, (unsigned)height, 0);
    /* a pixel of a panel is one of the screen, and of the VMU's a square of them */
    sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
    sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
}

static int make(void)
{
    static int failed;

    if (slots || failed) {
        return slots != NULL;
    }
    slots = gxm_memory("hud", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, (SLOTS * sizeof *slots + 0xfff) & ~0xfffU, 0);
    if (!slots) {
        failed = 1;
        fprintf(stderr, "hud: no memory\n");
        return 0;
    }
    for (int i = 0; i < SLOTS; i++) {
        texture_of(&piece[SKILLS].texture[i], slots[i].page[0], HUD_PAGE_W, HUD_PAGE_H);
        texture_of(&piece[LIKES].texture[i], slots[i].page[1], HUD_PAGE_W, HUD_PAGE_H);
        texture_of(&piece[SCREEN].texture[i], slots[i].screen, VMU_W, VMU_H);
    }
    return 1;
}

/* the next slot of a piece, which no picture the GPU still draws has */
static int next(int which)
{
    return piece[which].at = (piece[which].at + 1) % SLOTS;
}

static void pages(const struct chao_stats *chao)
{
    static uint32_t page[HUD_PAGE_H][HUD_PAGE_W]; /* the slots are slow to read, and a page is made by reading it */
    const int first = piece[SKILLS].at < 0;

    if (first || memcmp(chao->name, page_chao.name, sizeof chao->name) ||
        memcmp(chao->skill, page_chao.skill, sizeof chao->skill)) {
        hud_page_skills(chao, page);
        memcpy(slots[next(SKILLS)].page[0], page, sizeof page);
    }
    if (first || memcmp(chao->like, page_chao.like, sizeof chao->like)) {
        hud_page_likes(chao, page);
        memcpy(slots[next(LIKES)].page[1], page, sizeof page);
    }
    page_chao = *chao;
}

static void screen(const struct hud_view *view, unsigned paper)
{
    static uint32_t made[VMU_W * VMU_H];

    if (piece[SCREEN].at >= 0 && view->count == screen_of.count && view->color == screen_of.color &&
        paper == screen_of.paper) {
        return;
    }
    vmu_paint(view->picture, view->color, paper, made);
    memcpy(slots[next(SCREEN)].screen, made, sizeof made);
    screen_of.count = view->count;
    screen_of.color = view->color;
    screen_of.paper = paper;
}

static void lay(int which, float x, float y, float width, float height, void *(*room)(uint32_t bytes))
{
    SceGxmContext *c = vita2d_get_context();
    vita2d_texture_vertex *v = room(4 * sizeof *v);
    void *uniforms;

    if (!v || sceGxmReserveVertexDefaultUniformBuffer(c, &uniforms) < 0) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        const float right = (float)(i & 1), low = (float)(i >> 1);

        v[i] = (vita2d_texture_vertex){.x = x + right * width, .y = y + low * height, .z = 0.5F, .u = right, .v = low};
    }
    sceGxmSetUniformDataF(uniforms, _vita2d_textureWvpParam, 0, 16, _vita2d_ortho_matrix);
    sceGxmSetFragmentTexture(c, 0, &piece[which].texture[piece[which].at]);
    sceGxmSetVertexStream(c, 0, v);
    sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, vita2d_get_linear_indices(), 4);
}

int hud_view_draw(const struct hud_view *view, float width, void *(*room)(uint32_t bytes))
{
    const int bars = (int)((SCREEN_W - width) / 2), wide = bars < HUD_PAGE_W;
    /* the middle of a bar in 4:3, and near the side in 16:9 */
    const float left = wide ? 20.0F : (float)((bars - HUD_PAGE_W) / 2);
    const float right = SCREEN_W - left - HUD_PAGE_W;
    const int zoom = wide ? 3 : 2;
    const float screen_w = (float)(VMU_W * zoom), screen_h = (float)(VMU_H * zoom);
    const float screen_y = wide ? 120.0F : 150.0F;
    SceGxmContext *c = vita2d_get_context();

    if (!view->stats && !view->vmu) {
        return 1;
    }
    if (!make()) {
        return 0;
    }
    if (view->stats) {
        pages(&view->chao);
    }
    if (view->vmu) {
        screen(view, wide ? PAPER : 255);
    }
    sceGxmSetViewport(c, SCREEN_W / 2.0F, SCREEN_W / 2.0F, SCREEN_H / 2.0F, -SCREEN_H / 2.0F, 0.5F, 0.5F);
    sceGxmSetRegionClip(c, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
    sceGxmSetCullMode(c, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(c, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(c, SCE_GXM_DEPTH_WRITE_DISABLED);
    sceGxmSetVertexProgram(c, _vita2d_textureVertexProgram);
    sceGxmSetFragmentProgram(c, _vita2d_textureFragmentProgram);
    if (view->stats) {
        lay(SKILLS, left, 150.0F, HUD_PAGE_W, HUD_PAGE_H, room);
        lay(LIKES, right, screen_y + screen_h + 12.0F, HUD_PAGE_W, HUD_PAGE_H, room);
    }
    if (view->vmu) {
        lay(SCREEN, wide ? SCREEN_W - left - screen_w : right + (HUD_PAGE_W - screen_w) / 2, screen_y, screen_w, screen_h, room);
    }
    return 1;
}
