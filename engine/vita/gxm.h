/* the picture on the Vita's GPU. the game's thread hands over each picture's records and goes on; a thread on core 1 reads
 * them (scene.c) and draws */
#ifndef VITA_GXM_H
#define VITA_GXM_H
#include <stddef.h>
#include <stdint.h>
#include <psp2/gxm.h>

/* 1, or 0 where there is no picture, which the log explains */
int gxm_open(void);
/* native_picture_sink's: it waits while two pictures are in hand */
void gxm_picture(const uint8_t *records, size_t bytes);
/* wait until the last picture is drawn, a second at most */
/* waits for the draw thread to rest. 0 if it still draws after a second */
int gxm_wait(void);
/* a line for the log: pictures, draws, what was left out, times, memory */
void gxm_report(void);
extern unsigned long long gxm_waited;
/* the microseconds core 1 took for the last picture, its records' end to end */
extern volatile unsigned gxm_took;
/* gputime=1 in run.txt: after each swap the draw thread waits for the GPU (sceGxmFinish) and the log tells that wait
 * a picture, which perturbs the pace: a test's alone */
extern int gxm_gpu_time;
/* a block of the type given, mapped for the GPU to read, and to write where writable: NULL, logged, where there is none */
void *gxm_memory(const char *name, uint32_t type, uint32_t size, int writable);
/* a program of the source given, kept in shaders.bin as the game's own are, by its slot below GXM_OTHER_PROGRAMS: NULL,
 * logged, where it doesn't compile. the draw thread's once it runs, but the panel's first pick calls it from the game thread, safe as the draw thread is idle then. the program stays while the app does */
#define GXM_OTHER_PROGRAMS 8
const SceGxmProgram *gxm_program(uint32_t slot, const char *source, int fragment);
/* the settings panel (engine/sa1/panel.h) over the frozen picture, at each vsync the panel holds the game: the first
 * call after a picture waits for the drawing and copies the screen; each draws that copy, the panel, and swaps. the
 * end tells the log what it cost and frees the copy's texture, at every close */
struct panel_view;
int gxm_hold_show(const struct panel_view *view);
void gxm_hold_end(void); /* microseconds the game's thread waited for the drawing */

/* textures (textures.c). the game's thread makes them as the game loads them, and each lives until the game lets it go and
 * the last picture that shows it is drawn */
struct gxm_texture;
int textures_open(void);
/* the texture of a record's file word, which textures.c put there, or one made from the texels that follow its record */
struct gxm_texture *textures_from_record(uint32_t word);
struct gxm_texture *textures_make(const uint8_t *chunk, uint32_t length);
void textures_drop(struct gxm_texture *texture); /* at once */
const void *textures_texels(const struct gxm_texture *texture, uint32_t *width, uint32_t *height, uint32_t *format,
                            uint32_t *levels, uint32_t *linear);
void textures_report(uint32_t *count, uint32_t *kilobytes, uint32_t *refused);
#endif
