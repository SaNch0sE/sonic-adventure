/* see about.h */
#include "about.h"

#include <psp2/io/devctl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <string.h>

/* the lines of a taiHEN config that aren't notes, each plugin with its file's size: that tells one version of
 * kubridge from another. the Vita gives an app no list of the kernel's modules */
static int plugins_tell(const char *path)
{
    char line[256];
    FILE *file = fopen(path, "r");

    if (!file) {
        return 0;
    }
    fprintf(stderr, "plugins: %s\n", path);
    for (int lines = 0; lines < 80 && fgets(line, sizeof line, file);) {
        char *at = line + strspn(line, " \t");
        SceIoStat stat;

        at[strcspn(at, "\r\n")] = 0;
        if (!*at || *at == '#') {
            continue;
        }
        lines++;
        if (*at == '*') {
            fprintf(stderr, "plugins: %s\n", at);
        } else if (sceIoGetstat(at, &stat) < 0) {
            fprintf(stderr, "plugins:   %s, NO SUCH FILE\n", at);
        } else {
            fprintf(stderr, "plugins:   %s, %lld bytes\n", at, (long long)stat.st_size);
        }
    }
    fclose(file);
    return 1;
}

void about_tell(void)
{
    SceKernelSystemSwVersion system = {.size = sizeof system};
    SceIoDevInfo card = {0};

    fprintf(stderr, "port: Sonic Adventure for PS Vita %s, built %s\n", PORT_VERSION, __DATE__);
    sceKernelGetSystemSwVersion(&system);
    /* HENkaku can have the system tell a later firmware than the Vita runs */
    fprintf(stderr, "vita: model %#x, firmware told as %s\n", (unsigned)sceKernelGetModel(), system.versionString);
    if (sceIoDevctl("ux0:", 0x3001, NULL, 0, &card, sizeof card) >= 0) {
        fprintf(stderr, "vita: ux0: has %lld MB free of %lld\n", (long long)(card.free_size >> 20),
                (long long)(card.max_size >> 20));
    }
    /* taiHEN reads the first of these that is there */
    if (!plugins_tell("ux0:tai/config.txt") && !plugins_tell("ur0:tai/config.txt")) {
        fprintf(stderr, "plugins: no config.txt\n");
    }
}
