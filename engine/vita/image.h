/* the game's disc as a raw image: its data track of 2352-byte sectors, which gdfs.c reads by these names in place of
 * the host's files and directories. a path is the disc's, below image_open's track */
#ifndef IMAGE_H
#define IMAGE_H
#include <stdio.h>

struct image_folder;
struct image_entry {
    char d_name[64];
};

/* open the track at path, whose first sector is the disc's sector first. 0 where it holds no ISO 9660 volume */
int image_open(const char *path, unsigned first);
/* the time reads took so far, in microseconds, where a clock is set */
extern unsigned long long (*image_clock)(void);
extern unsigned long long image_spent;
extern unsigned long image_reads, image_bytes;

FILE *image_fopen(const char *path, const char *mode);
struct image_folder *image_opendir(const char *path);
struct image_entry *image_readdir(struct image_folder *folder);
int image_closedir(struct image_folder *folder);

#ifdef IMAGE_IN_PLACE
#define fopen image_fopen
#define DIR struct image_folder
#define dirent image_entry
#define opendir image_opendir
#define readdir image_readdir
#define closedir image_closedir
#endif
#endif
