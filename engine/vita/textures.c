#include <psp2/gxm.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <stdlib.h>

#include "gxm.h"
#include "native.h"
#include "texels.h"

#define POOL (48U << 20)
#define RECORDS 16384

struct gxm_texture {
    void *at;
    struct texels texels;
    int named; /* a record gave it to the drawing thread, which lets it go */
};
static struct gxm_texture *of_record[RECORDS]; /* the game's thread's: by its records of texture memory */
static SceClibMspace pool;
static int lock;
static uint32_t held, held_bytes, refused;

struct gxm_texture *textures_make(const uint8_t *chunk, uint32_t length)
{
    struct gxm_texture *t = calloc(1, sizeof *t);

    if (!t) {
        return NULL;
    }
    if (!texels_head(chunk, length, &t->texels)) {
        __atomic_fetch_add(&refused, 1, __ATOMIC_RELAXED);
        free(t);
        return NULL;
    }
    sceKernelWaitSema(lock, 1, NULL);
    t->at = sceClibMspaceMemalign(pool, 64, t->texels.bytes);
    held += t->at != NULL;
    held_bytes += t->at ? t->texels.bytes : 0;
    sceKernelSignalSema(lock, 1);
    if (!t->at) {
        __atomic_fetch_add(&refused, 1, __ATOMIC_RELAXED);
        free(t);
        return NULL;
    }
    texels_write(chunk, &t->texels, t->at);
    return t;
}

void textures_drop(struct gxm_texture *t)
{
    if (!t) {
        return;
    }
    sceKernelWaitSema(lock, 1, NULL);
    sceClibMspaceFree(pool, t->at);
    held--;
    held_bytes -= t->texels.bytes;
    sceKernelSignalSema(lock, 1);
    free(t);
}

/* ---- the game's thread ---- */
static void loaded(uint32_t slot, const uint8_t *chunk, uint32_t length)
{
    if (slot < RECORDS && slot && !of_record[slot]) {
        of_record[slot] = textures_make(chunk, length);
    }
}

static uint32_t named(uint32_t slot)
{
    struct gxm_texture *t = slot < RECORDS ? of_record[slot] : NULL;

    if (t) {
        t->named = 1;
    }
    return (uint32_t)(uintptr_t)t;
}

static void released(uint32_t slot)
{
    struct gxm_texture *t = slot < RECORDS ? of_record[slot] : NULL;

    if (slot < RECORDS) {
        of_record[slot] = NULL;
    }
    /* one the records named goes by its record's SA_CAP_FREE */
    if (t && !t->named) {
        textures_drop(t);
    }
}

static const struct native_texels hooks = {loaded, named, released};

int textures_open(void)
{
    void *at = NULL;
    int block = sceKernelAllocMemBlock("textures", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, POOL, NULL);

    if (block < 0 || sceKernelGetMemBlockBase(block, &at) < 0 || sceGxmMapMemory(at, POOL, SCE_GXM_MEMORY_ATTRIB_READ) < 0 ||
        !(pool = sceClibMspaceCreate(at, POOL)) || (lock = sceKernelCreateSema("textures", 0, 1, 1, NULL)) < 0) {
        return 0;
    }
    native_texels = &hooks;
    return 1;
}

struct gxm_texture *textures_from_record(uint32_t word)
{
    return (struct gxm_texture *)(uintptr_t)word;
}

const void *textures_texels(const struct gxm_texture *t, uint32_t *width, uint32_t *height, uint32_t *format,
                            uint32_t *levels, uint32_t *linear)
{
    *width = t->texels.width;
    *height = t->texels.height;
    *format = t->texels.format;
    *levels = t->texels.levels;
    *linear = t->texels.linear;
    return t->at;
}

void textures_report(uint32_t *count, uint32_t *kilobytes, uint32_t *left_out)
{
    *count = held;
    *kilobytes = held_bytes / 1024;
    *left_out = refused;
}
