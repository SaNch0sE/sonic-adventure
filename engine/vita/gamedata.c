/* the disc's data, loaded into the program at its start. The program is built with stand-ins for the disc's data,
 * which lay out as the data does; tools/recipe.py bake writes, from the recipe and the user's own disc, the file
 * that puts each byte of the data where its stand-in is, and each pointer that differs back. The file gives link
 * addresses: the loader moves each by where the Vita placed the segment it lies in, which the anchors tell */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gamedata.h"

/* one word in each segment, at a link address bake reads from the program's symbols */
const volatile uint32_t gamedata_text_anchor = 0x54414753U;
volatile uint32_t gamedata_data_anchor = 0x41444753U;
/* the last bytes of the program. a program's bss is given by two marks (loads.c), and TIKAL_PROG's, the last, ended where
 * the segment does. vita-elf-create leaves an address in no segment as it is linked, so where the Vita moved the segment
 * up, that bss came out nearly 4 GB long, and zeroing it was a fault. native.mk checks that this lies last */
__attribute__((section(".noinit"), used)) char program_last[16];

#define CHUNK 0x100000

struct reader {
    SceUID fd;
    uint8_t *buffer;
    uint32_t at, held;
    uint64_t read, size;
};

/* the next n bytes of the file into to, or to NULL to skip them; 0 where the file ends first */
static int take(struct reader *r, void *to, uint32_t n)
{
    uint8_t *out = to;

    while (n) {
        uint32_t step;

        if (r->at == r->held) {
            int got = sceIoRead(r->fd, r->buffer, CHUNK);

            if (got <= 0) {
                return 0;
            }
            r->at = 0;
            r->held = (uint32_t)got;
            r->read += (uint32_t)got;
        }
        step = r->held - r->at < n ? r->held - r->at : n;
        if (out) {
            memcpy(out, r->buffer + r->at, step);
            out += step;
        }
        r->at += step;
        n -= step;
    }
    return 1;
}

struct segments {
    uint32_t text_lo, text_hi, data_lo, data_hi;
    intptr_t text_by, data_by;
};

/* where the link address lies now, or 0 where it lies in neither segment. end allows the address one past a
 * segment's end, as a pointer to the end of an array is */
static uintptr_t moved(const struct segments *s, uint32_t address, int end)
{
    if (address >= s->text_lo && (address < s->text_hi || (end && address == s->text_hi))) {
        return (uintptr_t)(address + s->text_by);
    }
    if (address >= s->data_lo && (address < s->data_hi || (end && address == s->data_hi))) {
        return (uintptr_t)(address + s->data_by);
    }
    return 0;
}

/* whether the file was baked for this very program: each anchor lies as far into the segment the Vita placed as
 * it lies into its link range, and each segment holds that range. a file of another build fails here */
static int fits(const uint32_t *head)
{
    SceKernelModuleInfo info = {.size = sizeof info};
    const uintptr_t anchors[2] = {(uintptr_t)&gamedata_text_anchor, (uintptr_t)&gamedata_data_anchor};
    SceUID module = sceKernelGetModuleIdByAddr((void *)anchors[0]);

    if (module < 0 || sceKernelGetModuleInfo(module, &info) < 0) {
        fprintf(stderr, "gamedata: no module info: %#x\n", module);
        return 0;
    }
    for (int k = 0; k < 2; k++) {
        uint32_t link = head[2 + k], lo = head[4 + 2 * k], hi = head[5 + 2 * k];
        int found = 0;

        for (int g = 0; g < 4; g++) {
            uintptr_t at = (uintptr_t)info.segments[g].vaddr;

            if (!at || anchors[k] < at || anchors[k] >= at + info.segments[g].memsz) {
                continue;
            }
            found = 1;
            if (anchors[k] - at != link - lo || info.segments[g].memsz < hi - lo) {
                fprintf(stderr, "gamedata: the file is for another build: segment %d's anchor at +%#x of %#x bytes, "
                        "the file's at +%#x of %#x\n", g, (unsigned)(anchors[k] - at),
                        (unsigned)info.segments[g].memsz, (unsigned)(link - lo), (unsigned)(hi - lo));
                return 0;
            }
        }
        if (!found) {
            fprintf(stderr, "gamedata: anchor %d lies in no segment of the module\n", k);
            return 0;
        }
    }
    return 1;
}

int gamedata_load(const char *path, void (*progress)(unsigned done, unsigned total))
{
    SceInt64 began = sceKernelGetProcessTimeWide();
    struct reader r = {0};
    struct segments s;
    uint32_t head[10], k;
    uint8_t *word_rows = NULL;
    int ok = 0;

    r.fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (r.fd < 0) {
        fprintf(stderr, "gamedata: no file %s: %#x\n", path, r.fd);
        return 0;
    }
    r.size = (uint64_t)sceIoLseek(r.fd, 0, SCE_SEEK_END);
    sceIoLseek(r.fd, 0, SCE_SEEK_SET);
    if (!(r.buffer = malloc(CHUNK))) {
        fprintf(stderr, "gamedata: no room for the buffer\n");
        goto done;
    }
    if (!take(&r, head, sizeof head) || memcmp(head, "SAGB", 4) || head[1] != 1) {
        fprintf(stderr, "gamedata: %s isn't version 1 gamedata\n", path);
        goto done;
    }
    if (!fits(head)) {
        goto done;
    }
    s.text_lo = head[4];
    s.text_hi = head[5];
    s.data_lo = head[6];
    s.data_hi = head[7];
    s.text_by = (intptr_t)((uintptr_t)&gamedata_text_anchor - head[2]);
    s.data_by = (intptr_t)((uintptr_t)&gamedata_data_anchor - head[3]);
    fprintf(stderr, "gamedata: segments moved by %+ld and %+ld, %u pointers, %u runs, %llu KB\n", (long)s.text_by,
            (long)s.data_by, (unsigned)head[8], (unsigned)head[9], (unsigned long long)(r.size / 1024));
    /* the pointers come first in the file and go in last, over the runs */
    if (head[8] && !(word_rows = malloc((size_t)head[8] * 8))) {
        fprintf(stderr, "gamedata: no room for %u pointers\n", (unsigned)head[8]);
        goto done;
    }
    if (head[8] && !take(&r, word_rows, head[8] * 8)) {
        fprintf(stderr, "gamedata: the file ends in its pointers\n");
        goto done;
    }
    for (k = 0; k < head[9]; k++) {
        uint32_t run[2];
        uintptr_t to;

        if (!take(&r, run, sizeof run)) {
            fprintf(stderr, "gamedata: the file ends at run %u of %u\n", (unsigned)k, (unsigned)head[9]);
            goto done;
        }
        to = moved(&s, run[0], 0);
        if (!to || !moved(&s, run[0] + run[1], 1)) {
            fprintf(stderr, "gamedata: run %u, %#x+%u, lies outside the program\n", (unsigned)k, (unsigned)run[0],
                    (unsigned)run[1]);
            goto done;
        }
        if (!take(&r, (void *)to, run[1]) || !take(&r, NULL, -run[1] & 3)) {
            fprintf(stderr, "gamedata: the file ends in run %u\n", (unsigned)k);
            goto done;
        }
        if (progress && !(k & 1023)) {
            progress((unsigned)(r.read >> 10), (unsigned)(r.size >> 10));
        }
    }
    for (k = 0; k < head[8]; k++) {
        uint32_t address, value;
        uintptr_t to, points;

        memcpy(&address, word_rows + k * 8, 4);
        memcpy(&value, word_rows + k * 8 + 4, 4);
        to = moved(&s, address, 0);
        points = moved(&s, value, 1);
        if (!to || !points) {
            fprintf(stderr, "gamedata: pointer %u at %#x to %#x lies outside the program\n", (unsigned)k,
                    (unsigned)address, (unsigned)value);
            goto done;
        }
        memcpy((void *)to, &points, 4);
    }
    if (progress) {
        progress((unsigned)(r.size >> 10), (unsigned)(r.size >> 10));
    }
    ok = 1;
    fprintf(stderr, "gamedata: loaded in %lld ms\n", (long long)((sceKernelGetProcessTimeWide() - began) / 1000));
done:
    free(word_rows);
    free(r.buffer);
    sceIoClose(r.fd);
    return ok;
}
