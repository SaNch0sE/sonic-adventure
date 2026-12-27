/* a sound bank the disc lacks, src/sound/sound.c on a host with a disc of the
 * test's own. EV0072, Amy's last scene, asks for e_0072.mlt, which the disc
 * lacks. the test checks that sound_load_file returns from such a name with
 * nothing read or sent to the sound memory, and that it still reads, closes
 * and sends a file that is there.
 * engine-test runs this, and tests/test_sound_bank.py builds it again for
 * make test. it includes sound.c whole and links by --gc-sections, which
 * drops the functions the test doesn't call, and the game they need. it
 * returns 0, or prints the line of the first check that fails and returns
 * 1 */
#include <stdio.h>
#include <string.h>

#include "sound/sound.c"

static int disc_file;
static int reads;
static int closes;
static int sent;

GDFS gdFsOpen(const char *name, GDFS_DIRREC dir)
{
    (void)dir;
    return strcmp(name, "e_0071.mlt") ? NULL : (GDFS)&disc_file;
}
Bool gdFsGetFileSize(GDFS file, Sint32 *size)
{
    if (file == NULL) {
        return FALSE;
    }
    *size = 1;
    return TRUE;
}
void loader_must_read(GDFS file, const char *name, Sint32 sectors, void *dest)
{
    (void)file, (void)name, (void)sectors, (void)dest;
    reads++;
}
void gdFsClose(GDFS file)
{
    (void)file;
    closes++;
}
SDE_ERR sdMemBlkCreate(SDMEMBLK *block)
{
    *block = (SDMEMBLK)&disc_file;
    return SDE_ERR_NOTHING;
}
SDE_ERR sdMemBlkDestroy(SDMEMBLK block)
{
    (void)block;
    return SDE_ERR_NOTHING;
}
SDE_ERR sdMemBlkSetPrm(SDMEMBLK block, const void *data, const Sint32 size,
                       const SD_MEMBLK_CALLBACK_FUNC func,
                       const void *with)
{
    (void)block, (void)data, (void)size, (void)func, (void)with;
    return SDE_ERR_NOTHING;
}
SDE_ERR sdMultiUnitDownload(SDMEMBLK block)
{
    (void)block;
    sent++;
    return SDE_ERR_NOTHING;
}

#define CHECK(c)                                                               \
    do {                                                                       \
        if (!(c)) {                                                            \
            printf("sound_bank: line %d: %s\n", __LINE__, #c);                 \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main(void)
{
    sound_load_file("e_0072.mlt");
    CHECK(reads == 0);
    CHECK(closes == 0);
    CHECK(sent == 0);
    sound_load_file("e_0071.mlt");
    CHECK(reads == 1);
    CHECK(closes == 1);
    CHECK(sent == 1);
    return 0;
}
