/* the message window's texture as its draws see it. src/system/util.c's
 * bitmaps upload through a queue that the frame's end flushes. on the
 * Dreamcast the TA draws the frame after that flush, so a draw queued before
 * it shows the texture as the flush leaves it. the port's records name a
 * texture at its draw instead, so the port uploads a bitmap as it is queued.
 * this test links util.c with stand-ins for Ninja, in which a loaded
 * texture's memory word holds the first pixel it was loaded from */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "hud/hud.h"
#include "system/bitmap.h"
#include "system/frame.h"
#include "system/language.h"
#include "system/pad.h"
#include "system/task.h"
#include "system/thread.h"
#include "system/util.h"

extern int texture_queue_count;
void bitmap_flush_queue(void);

static int failures;
static const NJS_TEXLIST *current;
static long drawn = -1; /* the first pixel the last textured draw showed */

#define CHECK(what, got, want)                                                \
    do {                                                                       \
        long got_ = (long)(got), want_ = (long)(want);                        \
        if (got_ != want_) {                                                   \
            printf("FAIL %s: %#lx, not %#lx\n", what, got_, want_);           \
            failures++;                                                        \
        }                                                                      \
    } while (0)

/* ---- the game's stand-ins: none of them runs in this test ---- */
int frame_step;
int text_language;
PDS_PERIPHERAL *per_info[PAD_PORTS];

void *heap_alloc(int size) { return malloc((size_t)size); }
void heap_free(void *mem) { free(mem); }
int play_time_get(void) { return 0; }

void present_untexture(const NJS_TEXLIST *texlist) { (void)texlist; }

int string_vformat(char *buffer, const char *format, va_list args)
{
    return vsprintf(buffer, format, args);
}

struct thread *thread_create(void *entry, void *arg, int size)
{
    (void)entry;
    (void)arg;
    (void)size;
    return NULL;
}

struct thread *thread_create_child(struct thread *parent, void *entry,
                                   void *arg, int size)
{
    (void)parent;
    return thread_create(entry, arg, size);
}

void *thread_get_data(struct thread *thread)
{
    (void)thread;
    return NULL;
}

void thread_set_destructor(struct thread *thread, void (*destructor)(void))
{
    (void)thread;
    (void)destructor;
}

void thread_set_status(struct thread *thread, int status)
{
    (void)thread;
    (void)status;
}

void thread_yield(void) {}

/* ---- Ninja's stand-ins ---- */
void njSetTextureInfo(NJS_TEXINFO *info, Uint16 *addr, Sint32 type,
                      Sint32 width, Sint32 height)
{
    info->texaddr = addr;
    info->texsurface.Type = (Uint32)type;
    info->texsurface.nWidth = (Uint32)width;
    info->texsurface.nHeight = (Uint32)height;
}

void njSetTextureName(NJS_TEXNAME *texname, void *addr, Uint32 globalIndex,
                      Uint32 attr)
{
    (void)globalIndex;
    texname->filename = addr;
    texname->attr = attr;
    texname->texaddr = 0;
}

Sint32 njLoadTexture(NJS_TEXLIST *texlist)
{
    NJS_TEXNAME *name = &texlist->textures[0];
    const NJS_TEXINFO *info = name->filename;

    name->texaddr = 0x10000U | *(const Uint16 *)info->texaddr;
    return 1;
}

Sint32 njReleaseTexture(NJS_TEXLIST *texlist)
{
    texlist->textures[0].texaddr = 0;
    return 1;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    current = texlist;
    return 1;
}

Sint32 njSetTextureNum(Uint32 n)
{
    (void)n;
    return 1;
}

void njTextureFilterMode(Int mode) { (void)mode; }
void njColorBlendingMode(Int target, Int mode)
{
    (void)target;
    (void)mode;
}

void njDrawPolygon2D(NJS_POINT2COL *p, Int count, Float pri, Uint32 attr)
{
    (void)p;
    (void)count;
    (void)pri;
    if (attr & NJD_USE_TEXTURE) {
        Uint32 word = current->textures[0].texaddr;

        drawn = word ? (long)(word & 0xffff) : -1;
    }
}

int main(void)
{
    struct bitmap window;

    bitmap_init_window(&window);
    window.mode = BITMAP_PLAIN;
    window.back_color.argb.a = 0;
    window.text_color.argb.a = 0xff;

    /* the first page, uploaded at a frame's end */
    window.pixels[0] = 0x1111;
    bitmap_queue(&window);
    bitmap_flush_queue();
    bitmap_draw(&window);
    CHECK("the first page's draw", drawn, 0x1111);

    /* the next page, written and queued, then drawn in the same frame, as
     * event_message_show and message_show do */
    window.pixels[0] = 0x2222;
    bitmap_queue(&window);
    CHECK("a queued bitmap still counts for the split frame",
          texture_queue_count, 1);
    bitmap_draw(&window);
    CHECK("the next page's first draw, before the frame's end", drawn, 0x2222);

    bitmap_flush_queue();
    bitmap_draw(&window);
    CHECK("the next page's draw after the frame's end", drawn, 0x2222);
    CHECK("the queue after the frame's end", texture_queue_count, 0);

    if (failures) {
        return 1;
    }
    printf("bitmap_queue: ok\n");
    return 0;
}
